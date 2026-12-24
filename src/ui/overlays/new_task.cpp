// New task (opened from the Tasks page): add a task by voice or by typing it.
//   1. Listening: hold the big button and say the task ("Call mum tomorrow at five"). Turning it into words takes a
//      few seconds on the device. Or, with the Type button, typing: write the same on a keyboard and press OK.
//   2. Review: see what was understood, fix the day or clear the time, then Save. Retry goes back to 1.
// The words are turned into a title, day and time by game/features/task_parse.cpp.
// Opened from Session tasks (new_task_for_focus), the task also joins the focus session, and Save goes back there.
#include "game/features/task_parse.hpp"
#include "ui/page.hpp"

namespace ui {

static const char* const kDayChoices[] = {"Today", "Tomorrow", "No date"};
constexpr int kMaxTyped = 80; // characters
constexpr int kBottomY = -46; // the buttons along the bottom

enum class View { Listen, Type, Review };

// ============================================================ Widgets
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

// ============================================================ Overlay state
static bool s_recording = false; // the button is held down
static bool s_waiting = false;   // recorded: waiting for the words
static bool s_typing = false;    // the task was typed, not said
static std::string s_transcript; // the words said or typed
static pet::ParsedTask s_task;
static int s_day_choice = 0;     // index into kDayChoices
static bool s_for_focus = false; // opened from Session tasks: the task joins the focus session too

static void show_view(View view) {
  show(s_listen_view, view == View::Listen);
  show(s_type_view, view == View::Type);
  show(s_review_view, view == View::Review);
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
  on_click(s_time_button, [] { s_task.minute = -1; }); // a tap clears the time; say it again to set one

  lv_obj_t* retry = button(s_review_view, LV_SYMBOL_REFRESH " Retry", colors::tasks, 140, 52);
  lv_obj_align(retry, LV_ALIGN_CENTER, -76, 96);
  on_click(retry, [] { show_view(s_typing ? View::Type : View::Listen); }); // typed words are still there to fix
  lv_obj_t* save_button = button(s_review_view, LV_SYMBOL_OK " Save", colors::vitamins, 140, 52);
  button_fill(save_button, colors::vitamins, colors::ink);
  lv_obj_align(save_button, LV_ALIGN_CENTER, 76, 96);
  on_click(save_button, save);
}

static void create(lv_obj_t* layer) {
  page_title(layer, "New task");
  create_listen_view(layer);
  create_type_view(layer);
  create_review_view(layer);
  s_close = button(layer, LV_SYMBOL_CLOSE, colors::dim, 52, 52);
  on_click(s_close, [] { close_overlay(new_task_overlay); });
  show_view(View::Listen);
  lv_timer_create([](lv_timer_t*) { check_heard(); }, 150, nullptr);
}

static void refresh() {
  set_text(s_mic_text, "%s", s_waiting ? "Working..." : (s_recording ? "Listening..." : "Hold to talk"));
  set_text(s_hint, "%s", s_waiting ? "Working out what you said" : "e.g. \"Call mum tomorrow at five\"");
  set_text(s_heard, "%s: \"%s\"", s_typing ? "Typed" : "Heard", s_transcript.c_str());
  set_text(s_title, "%s", s_task.title.c_str());
  set_text(button_label(s_day_button), "%s", kDayChoices[s_day_choice]);
  if (s_task.minute >= 0)
    set_text(button_label(s_time_button), "%s  " LV_SYMBOL_CLOSE, clock_text(s_task.minute).c_str());
  else
    set_text(button_label(s_time_button), "No time");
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
