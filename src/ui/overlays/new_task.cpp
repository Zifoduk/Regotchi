// New task (opened from the Tasks page): add a task by voice or by typing it.
//   1. Listening: hold the big button and say the task ("Call mum tomorrow at five"). Turning it into words takes a
//      few seconds on the device. Or, with the Type button, typing: write the same on a keyboard and press OK.
//   2. Review: see what was understood, fix the day or the time, then Save. Retry goes back to 1.
//   3. Time (a tap on the time): a clock face like Android's. Tap or drag to the hour, then to the minute, then OK.
// The words are turned into a title, day and time by game/features/task_parse.cpp.
// Opened from Session tasks (new_task_for_focus), the task also joins the focus session, and Save goes back there.
#include <cmath>
#include <cstdlib>

#include "game/features/task_parse.hpp"
#include "ui/page.hpp"

namespace ui {

static const char* const kDayChoices[] = {"Today", "Tomorrow", "No date"};
constexpr int kMaxTyped = 80; // characters
constexpr int kBottomY = -46; // the buttons along the bottom

// The clock face. Hours are in two rings, as Android shows a 24-hour clock: 1 to 12 outside, 13 to 00 inside.
constexpr int kDialSize = 268;
constexpr int kOuterRadius = 111; // from the centre of the face to the middle of the numbers
constexpr int kInnerRadius = 73;
constexpr int kKnobSize = 40;
constexpr int kDeadCentre = 20; // a touch this close to the centre points nowhere
constexpr int kDragStart = 8;   // a finger that moved less than this is still a tap
constexpr int kNumbers = 12;    // in each ring
constexpr float kPi = 3.14159265f;

enum class View { Listen, Type, Review, Time };

// ============================================================ Widgets
static lv_obj_t* s_page_title;
static lv_obj_t* s_listen_view;
static lv_obj_t* s_mic_text; // "Hold to talk" / "Listening..." / "Working..."
static lv_obj_t* s_hint;     // under the microphone
static lv_obj_t* s_type_view;
static lv_obj_t* s_typed; // the text box
static lv_obj_t* s_close;
static lv_obj_t* s_review_view;
static lv_obj_t* s_heard; // what the microphone heard
static lv_obj_t* s_title; // the task title that will be saved
static lv_obj_t* s_day_button;
static lv_obj_t* s_time_button;
static lv_obj_t* s_time_view;
static lv_obj_t* s_hour_box; // the hour and minute above the clock face: the lit one is being picked
static lv_obj_t* s_minute_box;
static lv_obj_t* s_hand; // from the centre to the knob
static lv_obj_t* s_knob; // the disc round the picked number
static lv_obj_t* s_knob_dot;
static lv_obj_t* s_outer_numbers[kNumbers]; // clockwise from the top: hours or minutes
static lv_obj_t* s_inner_numbers[kNumbers]; // hours only

// ============================================================ Overlay state
static bool s_recording = false; // the button is held down
static bool s_waiting = false;   // recorded: waiting for the words
static bool s_typing = false;    // the task was typed, not said
static std::string s_transcript; // the words said or typed
static pet::ParsedTask s_task;
static int s_day_choice = 0;     // index into kDayChoices
static bool s_for_focus = false; // opened from Session tasks: the task joins the focus session too
// The time being picked. It becomes the task's with OK.
static int s_hour = 0, s_minute = 0;
static bool s_picking_hour = true;
static bool s_pointed = false;            // this touch pointed at a number
static int s_touch_x, s_touch_y;          // where this touch began
static bool s_dragging = false;           // it has moved too far to be a tap
static int s_hand_step = -1;              // where the hand is drawn: 0 to 59, clockwise from the top
static int s_hand_radius = 0;             // and how long it is
static lv_point_precise_t s_hand_line[2]; // LVGL keeps a pointer to these

static void show_view(View view) {
  show(s_listen_view, view == View::Listen);
  show(s_type_view, view == View::Type);
  show(s_review_view, view == View::Review);
  show(s_time_view, view == View::Time);
  show(s_page_title, view != View::Time); // the clock face needs the whole screen, and has its own Cancel
  show(s_close, view != View::Time);
  // Close shares the bottom with the Type or Speak button, except on the review.
  lv_obj_align(s_close, LV_ALIGN_BOTTOM_MID, view == View::Review ? 0 : -61, kBottomY);
}

// Works out the task from the words said or typed, and shows it.
static void review(const std::string& text) {
  s_transcript = text;
  s_task = pet::parse_task(text);
  if (s_task.title.empty()) s_task.title = text;
  if (s_task.day_offset == 1)
    s_day_choice = 1; // tomorrow
  else if (s_task.day_offset == 0 || s_task.minute >= 0)
    s_day_choice = 0; // today
  else
    s_day_choice = 2; // no date
  show_view(View::Review);
}

static void start_recording() {
  if (s_waiting) return;
  std::string problem = hw().speech_problem();
  if (!problem.empty()) {
    toast(problem);
    return;
  }
  s_recording = true;
  hw().speech_begin(); // no tap sound: the microphone would hear it
}

static void stop_recording() {
  if (!s_recording) return; // RELEASED and PRESS_LOST can both arrive
  s_recording = false;
  s_waiting = true;
  hw().speech_end();
}

// Forgets a recording under way, or the words still to come.
static void stop_listening() {
  if (s_recording || s_waiting) hw().speech_cancel();
  s_recording = false;
  s_waiting = false;
}

// From a timer, while waiting for the words.
static void check_heard() {
  if (!s_waiting) return;
  hal::SpeechStatus speech = hw().speech_status();
  if (speech.state == hal::SpeechState::Recording || speech.state == hal::SpeechState::Working) return;
  s_waiting = false;
  if (speech.state == hal::SpeechState::Heard && !speech.text.empty())
    review(speech.text);
  else
    toast(speech.state == hal::SpeechState::Failed ? speech.text : "Didn't catch that - hold and speak");
  update();
}

static void start_typing() {
  stop_listening();
  s_typing = true;
  show_view(View::Type);
}

static void start_speaking() {
  s_typing = false;
  show_view(View::Listen);
}

// The keyboard's OK key.
static void finish_typing() {
  std::string text = lv_textarea_get_text(s_typed);
  if (text.find_first_not_of(' ') == std::string::npos) {
    toast("Type the task first");
    return;
  }
  review(text);
}

// Opens the clock face on the task's time, or on the next whole hour if it has none.
static void pick_time() {
  int minute = s_task.minute >= 0 ? s_task.minute : (pet::minute_of_day(now()) / 60 + 1) * 60;
  s_hour = minute / 60 % 24;
  s_minute = minute % 60;
  s_picking_hour = true;
  s_pointed = false;
  show_view(View::Time);
}

// A finger on the clock face, at (x, y) from its centre: pick what it points at.
static void point_at(int x, int y, bool moved) {
  if (!moved) {
    s_pointed = s_dragging = false;
    s_touch_x = x;
    s_touch_y = y;
  } else if (std::abs(x - s_touch_x) + std::abs(y - s_touch_y) >= kDragStart) {
    s_dragging = true;
  }
  float distance = std::sqrt((float)(x * x + y * y));
  if (distance < kDeadCentre) return;
  s_pointed = true;
  float turn = std::atan2((float)x, (float)-y) / (2 * kPi); // clockwise from the top, -0.5 to 0.5
  if (turn < 0) turn += 1;
  int number = (int)std::lround(turn * kNumbers) % kNumbers;
  if (s_picking_hour) {
    bool inner = distance < (kOuterRadius + kInnerRadius) / 2;
    if (number == 0)
      s_hour = inner ? 0 : 12;
    else
      s_hour = inner ? number + 12 : number;
  } else {
    // A tap picks a number on the face; dragging reaches the minutes between them.
    s_minute = s_dragging ? (int)std::lround(turn * 60) % 60 : number * 5;
  }
}

// The finger left the clock face: with the hour picked, the minutes come next.
static void finish_pointing() {
  if (s_pointed) s_picking_hour = false;
  s_pointed = false;
}

static void use_picked_time() {
  s_task.minute = s_hour * 60 + s_minute;
  if (s_day_choice == 2) s_day_choice = 0; // a time with no day means today, as when it is said
  show_view(View::Review);
}

static void save() {
  pet::Time t = now();
  int day = s_day_choice == 2 ? -1 : pet::day_of(t) + s_day_choice;
  int minute = s_task.minute;
  // A time after midnight (but before the day starts at 04:00) belongs to the same game day.
  if (minute >= 0 && minute < pet::balance::kDayStartHour * 60) minute += 24 * 60;
  int id = game().add_task(s_task.title, day, minute);
  bool for_focus = s_for_focus; // closing forgets it
  close_overlay(new_task_overlay);
  if (for_focus) {
    game().pomodoro_set_task(id, 0);
    open_overlay(pomodoro_tasks_overlay);
    toast("Task added to the session");
  } else {
    toast(s_day_choice == 1 ? "Task added for tomorrow" : "Task added");
  }
  sound("reward");
}

void new_task_for_focus() {
  open_overlay(new_task_overlay); // after on_open, which starts it fresh
  s_for_focus = true;
}

// A small microphone drawn from shapes (the built-in symbol font has no microphone).
static lv_obj_t* mic_icon(lv_obj_t* parent, lv_color_t color) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, 40, 54);
  lv_obj_remove_flag(box, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  auto rectangle = [&](int width, int height, int x, int y, int radius) {
    lv_obj_t* r = lv_obj_create(box);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, width, height);
    lv_obj_set_style_radius(r, radius, 0);
    lv_obj_set_style_bg_color(r, color, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_align(r, LV_ALIGN_TOP_MID, x, y);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_CLICKABLE);
  };
  rectangle(18, 32, 0, 0, 9);            // capsule
  rectangle(4, 9, 0, 42, 0);             // stem
  rectangle(20, 4, 0, 50, 2);            // base
  lv_obj_t* cradle = lv_arc_create(box); // the U shape round the capsule
  lv_obj_set_size(cradle, 34, 34);
  lv_obj_align(cradle, LV_ALIGN_TOP_MID, 0, 10);
  lv_arc_set_bg_angles(cradle, 0, 180);
  lv_obj_remove_style(cradle, nullptr, LV_PART_KNOB);
  lv_obj_remove_style(cradle, nullptr, LV_PART_INDICATOR);
  lv_obj_set_style_arc_width(cradle, 4, LV_PART_MAIN);
  lv_obj_set_style_arc_color(cradle, color, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(cradle, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_remove_flag(cradle, LV_OBJ_FLAG_CLICKABLE);
  return box;
}

static void create_listen_view(lv_obj_t* layer) {
  s_listen_view = container(layer);
  lv_obj_t* mic = lv_button_create(s_listen_view);
  lv_obj_set_size(mic, 150, 150);
  lv_obj_set_style_radius(mic, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(mic, colors::tasks, 0);
  lv_obj_set_style_bg_color(mic, colors::alert, LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(mic, 0, 0);
  lv_obj_align(mic, LV_ALIGN_CENTER, 0, -10);
  lv_obj_remove_flag(mic, LV_OBJ_FLAG_SCROLL_CHAIN); // a long hold must not turn into a swipe
  lv_obj_t* icon = mic_icon(mic, colors::ink);
  lv_obj_align(icon, LV_ALIGN_CENTER, 0, -18);
  s_mic_text = label(mic, &lv_font_montserrat_16, colors::ink, "Hold to talk");
  lv_obj_align(s_mic_text, LV_ALIGN_CENTER, 0, 34);
  on_lv_event(mic, LV_EVENT_PRESSED, start_recording);
  on_lv_event(mic, LV_EVENT_RELEASED, stop_recording);
  on_lv_event(mic, LV_EVENT_PRESS_LOST, stop_recording); // finger slid off the button

  s_hint = label(s_listen_view, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_hint, LV_ALIGN_CENTER, 0, 96);
  lv_obj_t* type = button(s_listen_view, LV_SYMBOL_KEYBOARD "  Type", colors::tasks, 110, 52);
  lv_obj_align(type, LV_ALIGN_BOTTOM_MID, 32, kBottomY);
  on_click(type, start_typing);
}

static void create_type_view(lv_obj_t* layer) {
  s_type_view = container(layer);
  s_typed = lv_textarea_create(s_type_view);
  lv_obj_set_size(s_typed, 310, 44);
  lv_obj_align(s_typed, LV_ALIGN_TOP_MID, 0, 78);
  lv_textarea_set_one_line(s_typed, true);
  lv_textarea_set_max_length(s_typed, kMaxTyped);
  lv_textarea_set_placeholder_text(s_typed, "Call mum tomorrow at five");
  lv_obj_set_style_bg_color(s_typed, colors::panel, 0);
  lv_obj_set_style_border_color(s_typed, colors::tasks, 0);
  lv_obj_set_style_text_color(s_typed, colors::text, 0);

  // As wide as the round screen allows at this height, so the keys are as big as they can be.
  lv_obj_t* keyboard = lv_keyboard_create(s_type_view);
  lv_obj_set_size(keyboard, 410, 196);
  lv_obj_align(keyboard, LV_ALIGN_CENTER, 0, 14);
  lv_obj_set_style_bg_color(keyboard, colors::background, 0);
  lv_keyboard_set_textarea(keyboard, s_typed);
  on_lv_event(s_typed, LV_EVENT_READY, finish_typing);    // the OK and Enter keys
  on_lv_event(keyboard, LV_EVENT_CANCEL, start_speaking); // the keyboard key

  lv_obj_t* speak = button(s_type_view, "Speak", colors::tasks, 110, 52);
  lv_obj_align(speak, LV_ALIGN_BOTTOM_MID, 32, kBottomY);
  on_click(speak, start_speaking);
}

static void create_review_view(lv_obj_t* layer) {
  s_review_view = container(layer);
  s_heard = label(s_review_view, &lv_font_montserrat_14, colors::dim);
  lv_label_set_long_mode(s_heard, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(s_heard, 320);
  lv_obj_align(s_heard, LV_ALIGN_TOP_MID, 0, 84);
  s_title = label(s_review_view, &lv_font_montserrat_28, colors::text);
  lv_label_set_long_mode(s_title, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(s_title, 340);
  lv_obj_align(s_title, LV_ALIGN_CENTER, 0, -50);

  s_day_button = button(s_review_view, "", colors::tasks, 150, 44);
  lv_obj_align(s_day_button, LV_ALIGN_CENTER, -80, 24);
  on_click(s_day_button, [] { s_day_choice = (s_day_choice + 1) % 3; }); // Today -> Tomorrow -> No date
  s_time_button = button(s_review_view, "", colors::tasks, 150, 44);
  lv_obj_align(s_time_button, LV_ALIGN_CENTER, 80, 24);
  on_click(s_time_button, pick_time);

  lv_obj_t* retry = button(s_review_view, LV_SYMBOL_REFRESH " Retry", colors::tasks, 140, 52);
  lv_obj_align(retry, LV_ALIGN_CENTER, -76, 96);
  on_click(retry, [] { show_view(s_typing ? View::Type : View::Listen); }); // typed words are still there to fix
  lv_obj_t* save_button = button(s_review_view, LV_SYMBOL_OK " Save", colors::vitamins, 140, 52);
  button_fill(save_button, colors::vitamins, colors::ink);
  lv_obj_align(save_button, LV_ALIGN_CENTER, 76, 96);
  on_click(save_button, save);
}

// A big number above the clock face; a tap on it picks that part of the time.
static lv_obj_t* time_box(int x, bool hour) {
  lv_obj_t* box = button(s_time_view, "", colors::panel, 88, 54);
  lv_obj_set_style_radius(box, 12, 0);
  lv_obj_set_style_text_font(button_label(box), &lv_font_montserrat_48, 0);
  lv_obj_align(box, LV_ALIGN_TOP_MID, x, 36);
  on_click(box, [hour] { s_picking_hour = hour; });
  return box;
}

// Where a number sits, from the centre of the clock face. `step` is 0 to 59, clockwise from the top.
static lv_point_t dial_point(int step, int radius) {
  float angle = step * 2 * kPi / 60;
  return {(int32_t)std::lround(radius * std::sin(angle)), (int32_t)std::lround(-radius * std::cos(angle))};
}

static void create_time_view(lv_obj_t* layer) {
  s_time_view = container(layer);
  s_hour_box = time_box(-56, true);
  s_minute_box = time_box(56, false);
  lv_obj_t* colon = label(s_time_view, &lv_font_montserrat_48, colors::text, ":");
  lv_obj_align(colon, LV_ALIGN_TOP_MID, 0, 34);

  lv_obj_t* dial = backdrop(s_time_view, kDialSize);
  lv_obj_set_style_bg_color(dial, colors::panel, 0);
  lv_obj_align(dial, LV_ALIGN_TOP_MID, 0, 96);
  lv_obj_add_flag(dial, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(dial, LV_OBJ_FLAG_SCROLL_CHAIN); // a drag round the face must not turn into a swipe
  on_drag(dial, point_at);
  on_lv_event(dial, LV_EVENT_RELEASED, finish_pointing);

  // Under the numbers: the hand, the dot at the centre, and the knob.
  s_hand = lv_line_create(dial);
  lv_obj_set_size(s_hand, kDialSize, kDialSize);
  lv_obj_set_style_line_width(s_hand, 3, 0);
  lv_obj_set_style_line_color(s_hand, colors::tasks, 0);
  s_knob = backdrop(dial, kKnobSize);
  s_knob_dot = backdrop(s_knob, 6);
  lv_obj_t* centre = backdrop(dial, 10);
  lv_obj_set_style_bg_color(s_knob, colors::tasks, 0);
  lv_obj_set_style_bg_color(s_knob_dot, colors::ink, 0);
  lv_obj_set_style_bg_color(centre, colors::tasks, 0);
  lv_obj_center(centre);
  lv_obj_center(s_knob_dot);

  for (int i = 0; i < kNumbers; i++) {
    lv_point_t outer = dial_point(i * 5, kOuterRadius), inner = dial_point(i * 5, kInnerRadius);
    s_outer_numbers[i] = label(dial, &lv_font_montserrat_20, colors::text);
    lv_obj_align(s_outer_numbers[i], LV_ALIGN_CENTER, outer.x, outer.y);
    s_inner_numbers[i] = label(dial, &lv_font_montserrat_16, colors::dim, format("%02d", i ? i + 12 : 0).c_str());
    lv_obj_align(s_inner_numbers[i], LV_ALIGN_CENTER, inner.x, inner.y);
  }

  lv_obj_t* cancel = button(s_time_view, "Cancel", colors::dim, 82, 44);
  lv_obj_align(cancel, LV_ALIGN_TOP_MID, -88, 372);
  on_click(cancel, [] { show_view(View::Review); });
  lv_obj_t* no_time = button(s_time_view, "No time", colors::tasks, 82, 44);
  lv_obj_align(no_time, LV_ALIGN_TOP_MID, 0, 372);
  on_click(no_time, [] {
    s_task.minute = -1;
    show_view(View::Review);
  });
  lv_obj_t* ok = button(s_time_view, "OK", colors::vitamins, 82, 44);
  button_fill(ok, colors::vitamins, colors::ink);
  lv_obj_align(ok, LV_ALIGN_TOP_MID, 88, 372);
  on_click(ok, use_picked_time);
}

static void create(lv_obj_t* layer) {
  s_page_title = page_title(layer, "New task");
  create_listen_view(layer);
  create_type_view(layer);
  create_review_view(layer);
  create_time_view(layer);
  s_close = button(layer, LV_SYMBOL_CLOSE, colors::dim, 52, 52);
  on_click(s_close, [] { close_overlay(new_task_overlay); });
  show_view(View::Listen);
  lv_timer_create([](lv_timer_t*) { check_heard(); }, 150, nullptr);
}

static void refresh_time_box(lv_obj_t* box, int value, bool picking) {
  set_text(button_label(box), "%02d", value);
  set_text_color(button_label(box), picking ? colors::tasks : colors::text);
  lv_color_t fill = picking ? lv_color_mix(colors::tasks, colors::panel, 70) : colors::panel;
  set_bg_color(box, fill);
  set_border_color(box, fill);
}

static void refresh_time_view() {
  refresh_time_box(s_hour_box, s_hour, s_picking_hour);
  refresh_time_box(s_minute_box, s_minute, !s_picking_hour);

  bool inner = s_picking_hour && (s_hour == 0 || s_hour > 12);
  int step = s_picking_hour ? s_hour % 12 * 5 : s_minute;
  int radius = inner ? kInnerRadius : kOuterRadius;
  if (step != s_hand_step || radius != s_hand_radius) { // moving the hand redraws the face
    s_hand_step = step;
    s_hand_radius = radius;
    lv_point_t end = dial_point(step, radius);
    s_hand_line[0] = {kDialSize / 2, kDialSize / 2};
    s_hand_line[1] = {kDialSize / 2 + end.x, kDialSize / 2 + end.y};
    lv_line_set_points(s_hand, s_hand_line, 2);
    lv_obj_align(s_knob, LV_ALIGN_CENTER, end.x, end.y);
  }

  bool on_number = false; // the knob is (nearly) on a number, not between two
  for (int i = 0; i < kNumbers; i++) {
    int away = std::abs(step - i * 5);
    bool picked = std::min(away, 60 - away) <= 1;
    on_number = on_number || picked;
    if (s_picking_hour)
      set_text(s_outer_numbers[i], "%d", i ? i : 12);
    else
      set_text(s_outer_numbers[i], "%02d", i * 5);
    set_text_color(s_outer_numbers[i], picked && !inner ? colors::ink : colors::text);
    set_text_color(s_inner_numbers[i], picked && inner ? colors::ink : colors::dim);
    show(s_inner_numbers[i], s_picking_hour);
  }
  show(s_knob_dot, !on_number);
}

static void refresh() {
  set_text(s_mic_text, "%s", s_waiting ? "Working..." : (s_recording ? "Listening..." : "Hold to talk"));
  set_text(s_hint, "%s", s_waiting ? "Working out what you said" : "e.g. \"Call mum tomorrow at five\"");
  set_text(s_heard, "%s: \"%s\"", s_typing ? "Typed" : "Heard", s_transcript.c_str());
  set_text(s_title, "%s", s_task.title.c_str());
  set_text(button_label(s_day_button), "%s", kDayChoices[s_day_choice]);
  set_text(button_label(s_time_button), "%s", s_task.minute >= 0 ? clock_text(s_task.minute).c_str() : "Set time");
  refresh_time_view();
}

// Start fresh every time it opens.
static void on_open() {
  stop_listening();
  s_transcript.clear();
  s_task = {};
  lv_textarea_set_text(s_typed, "");
  start_speaking();
}

// Closed while recording or waiting for the words: they are no longer wanted.
static void on_close() {
  s_for_focus = false;
  stop_listening();
}

const Overlay new_task_overlay = {
    .name = "New task",
    .create = create,
    .refresh = refresh,
    .on_open = on_open,
    .on_close = on_close,
};

} // namespace ui
