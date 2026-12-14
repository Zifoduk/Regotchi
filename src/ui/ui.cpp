#include "ui/ui.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>

#include "clips.h"
#include "sprites.h"

namespace ui {

static pet::Game* g_game = nullptr;
static hal::Platform* g_hw = nullptr;
static lv_obj_t* g_tileview = nullptr;
static lv_obj_t* g_dots[kPageCount];
static bool g_ready = false;  // widgets all exist; refresh() may run

struct ToastItem {
  std::string text;
  std::function<void()> undo;
};
static lv_obj_t* g_toast = nullptr;
static lv_obj_t* g_toast_label = nullptr;
static lv_obj_t* g_toast_undo = nullptr;
static std::deque<ToastItem> g_toast_queue;
static std::function<void()> g_toast_undo_fn;
static uint32_t g_toast_until = 0;

pet::Game& game() { return *g_game; }
hal::Platform& hw() { return *g_hw; }
pet::Time now() { return g_hw->local_time(); }

// ------------------------------------------------------------------ helpers

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(l, text);
  return l;
}

void set_text(lv_obj_t* l, const char* fmt, ...) {
  char buf[256];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  if (std::strcmp(lv_label_get_text(l), buf) != 0) lv_label_set_text(l, buf);  // avoid needless redraws
}

const char* clock_text(int minute) {
  static char bufs[4][8];
  static int next = 0;
  char* b = bufs[next++ % 4];
  minute = ((minute % 1440) + 1440) % 1440;
  std::snprintf(b, 8, "%02d:%02d", minute / 60, minute % 60);
  return b;
}

lv_obj_t* sprite(lv_obj_t* parent, const char* name, int scale) {
  lv_obj_t* img = lv_image_create(parent);
  const lv_image_dsc_t* dsc = sprite_get(name);
  if (!dsc) {
    LV_LOG_WARN("missing sprite %s", name);
    return img;
  }
  lv_image_set_src(img, dsc);
  lv_obj_set_size(img, dsc->header.w * scale, dsc->header.h * scale);
  lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
  lv_image_set_antialias(img, false);  // nearest-neighbour: keep pixels square
  return img;
}

void set_sprite(lv_obj_t* img, const char* name) {
  const lv_image_dsc_t* dsc = sprite_get(name);
  if (!dsc) {
    LV_LOG_WARN("missing sprite %s", name);
    return;
  }
  if (lv_image_get_src(img) != dsc) lv_image_set_src(img, dsc);
}

lv_obj_t* button(lv_obj_t* parent, const char* text, lv_color_t color, int w, int h) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, col::panel(), 0);
  lv_obj_set_style_border_color(b, color, 0);
  lv_obj_set_style_border_width(b, 2, 0);
  lv_obj_set_style_radius(b, h / 2, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_bg_color(b, color, LV_STATE_PRESSED);
  lv_obj_t* l = label(b, &lv_font_montserrat_16, col::text(), text);
  lv_obj_center(l);
  return b;
}

void button_fill(lv_obj_t* b, lv_color_t fill, lv_color_t text_color) {
  lv_obj_set_style_bg_color(b, fill, 0);
  for (uint32_t i = 0; i < lv_obj_get_child_count(b); i++)
    if (lv_obj_check_type(lv_obj_get_child(b, (int32_t)i), &lv_label_class))
      lv_obj_set_style_text_color(lv_obj_get_child(b, (int32_t)i), text_color, 0);
}

lv_obj_t* ring(lv_obj_t* parent, int size, int width, int start_deg, int end_deg, lv_color_t color) {
  lv_obj_t* a = lv_arc_create(parent);
  lv_obj_set_size(a, size, size);
  lv_obj_center(a);
  lv_arc_set_bg_angles(a, start_deg, end_deg);
  lv_arc_set_range(a, 0, 100);
  lv_arc_set_value(a, 0);
  lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(a, width, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, color, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, color, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(a, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_arc_rounded(a, true, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(a, true, LV_PART_MAIN);
  return a;
}

lv_obj_t* page_ring(lv_obj_t* parent, lv_color_t color) { return ring(parent, kScreen - 16, 12, 115, 425, color); }

lv_obj_t* backdrop(lv_obj_t* parent, int diameter) {
  lv_obj_t* d = lv_obj_create(parent);
  lv_obj_remove_style_all(d);
  lv_obj_set_size(d, diameter, diameter);
  lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(d, col::backdrop(), 0);
  lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
  lv_obj_remove_flag(d, LV_OBJ_FLAG_CLICKABLE);
  return d;
}

lv_obj_t* bar(lv_obj_t* parent, int w, int h, lv_color_t color) {
  lv_obj_t* b = lv_bar_create(parent);
  lv_obj_set_size(b, w, h);
  lv_bar_set_range(b, 0, 100);
  lv_obj_set_style_bg_color(b, color, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(b, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_bg_color(b, color, LV_PART_INDICATOR);
  return b;
}

lv_obj_t* page_title(lv_obj_t* tile, const char* text) {
  lv_obj_t* t = label(tile, &lv_font_montserrat_20, col::pink(), text);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 44);
  return t;
}

lv_obj_t* overlay(const char*) {
  lv_obj_t* o = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, kScreen, kScreen);
  lv_obj_set_style_bg_color(o, col::bg(), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);  // swallow touches meant for the page behind
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
  return o;
}

void show(lv_obj_t* obj, bool visible) {
  if (visible == !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
  if (visible) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

// ------------------------------------------------------------------ toast

static void toast_show_next() {
  if (g_toast_queue.empty()) {
    show(g_toast, false);
    g_toast_undo_fn = nullptr;
    return;
  }
  ToastItem item = std::move(g_toast_queue.front());
  g_toast_queue.pop_front();
  lv_label_set_text(g_toast_label, item.text.c_str());
  g_toast_undo_fn = std::move(item.undo);
  show(g_toast_undo, (bool)g_toast_undo_fn);
  show(g_toast, true);
  lv_obj_move_foreground(g_toast);
  g_toast_until = lv_tick_get() + (g_toast_undo_fn ? 4000 : 2600);
}

static void toast_push(ToastItem item) {
  // A new undo replaces an undo toast still on screen: only the latest action can be undone.
  if (item.undo && g_toast_undo_fn) g_toast_until = 0;
  g_toast_queue.push_back(std::move(item));
  if (lv_obj_has_flag(g_toast, LV_OBJ_FLAG_HIDDEN) || g_toast_until == 0) toast_show_next();
}

void toast(const char* text) { toast_push({text, nullptr}); }
void toast_undo(const char* text, std::function<void()> undo) { toast_push({text, std::move(undo)}); }

static void toast_undo_clicked(lv_event_t*) {
  auto fn = std::move(g_toast_undo_fn);
  g_toast_undo_fn = nullptr;
  if (fn) fn();
  toast_show_next();
  pump();
}

static void toast_timer(lv_timer_t*) {
  if (!lv_obj_has_flag(g_toast, LV_OBJ_FLAG_HIDDEN) && lv_tick_get() >= g_toast_until) toast_show_next();
}

static void toast_create() {
  g_toast = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(g_toast);
  lv_obj_set_size(g_toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_max_width(g_toast, 320, 0);
  lv_obj_set_style_bg_color(g_toast, col::pink(), 0);
  lv_obj_set_style_bg_opa(g_toast, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(g_toast, 22, 0);
  lv_obj_set_style_pad_hor(g_toast, 16, 0);
  lv_obj_set_style_pad_ver(g_toast, 8, 0);
  lv_obj_set_style_pad_column(g_toast, 10, 0);
  lv_obj_set_flex_flow(g_toast, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(g_toast, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_align(g_toast, LV_ALIGN_TOP_MID, 0, 40);  // over the clock/title, never over the cat
  g_toast_label = label(g_toast, &lv_font_montserrat_16, col::ink());
  lv_label_set_long_mode(g_toast_label, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_max_width(g_toast_label, 260, 0);
  lv_obj_set_width(g_toast_label, LV_SIZE_CONTENT);
  g_toast_undo = lv_button_create(g_toast);
  lv_obj_set_size(g_toast_undo, 70, 32);
  lv_obj_set_style_radius(g_toast_undo, 16, 0);
  lv_obj_set_style_bg_color(g_toast_undo, col::ink(), 0);
  lv_obj_set_style_shadow_width(g_toast_undo, 0, 0);
  lv_obj_t* ul = label(g_toast_undo, &lv_font_montserrat_16, col::pink(), "Undo");
  lv_obj_center(ul);
  lv_obj_add_event_cb(g_toast_undo, toast_undo_clicked, LV_EVENT_CLICKED, nullptr);
  show(g_toast, false);
}

// ------------------------------------------------------------------ sound

struct Note { int hz, ms; };
struct Sound { const char* name; Note notes[6]; };
static const Sound kSounds[] = {
    {"tap", {{1200, 25}}},
    {"drink", {{900, 40}, {1300, 50}}},
    {"pill", {{1000, 60}, {1500, 60}}},
    {"reward", {{660, 70}, {880, 70}, {1320, 120}}},
    {"fanfare", {{523, 90}, {659, 90}, {784, 90}, {1046, 220}}},
    {"remind", {{880, 120}, {0, 80}, {880, 120}}},
    {"alarm", {{988, 150}, {0, 100}, {988, 150}}},
    {"sad", {{440, 120}, {330, 220}}},
    {"purr", {{140, 60}, {0, 30}, {140, 60}}},
    {"start", {{660, 60}, {990, 90}}},
};

static bool g_alarm_clip_on = false;  // the alarm clip is looping

// A clip in src/audio/<name>.wav (see tools/wav2c.py) plays instead of the beeps above.
// One clip plays at a time, so while the alarm clip loops other sounds fall back to beeps.
void sound(const char* name) {
  if (!g_game->st.settings.sound) return;
  const clip_entry_t* c = clip_get(name);
  if (c && !g_alarm_clip_on) {
    g_hw->play_clip(c->samples, c->count, false);
    return;
  }
  for (const Sound& s : kSounds) {
    if (std::strcmp(s.name, name) != 0) continue;
    for (const Note& n : s.notes) {
      if (n.ms == 0) break;
      g_hw->tone(n.hz, n.ms);
    }
    return;
  }
}

// The alarm sounds for as long as it rings: an alarm clip loops and stops the moment the
// alarm is dismissed, snoozed or muted; the beeps repeat on every tick of the alarm timer.
static void alarm_sound_update(bool tick) {
  bool ringing = g_game->st.alarm.ringing && g_game->st.settings.sound;
  const clip_entry_t* clip = clip_get("alarm");
  if (clip) {
    if (ringing && !g_alarm_clip_on) g_hw->play_clip(clip->samples, clip->count, true);
    if (!ringing && g_alarm_clip_on) g_hw->stop_clip();
    g_alarm_clip_on = ringing;
  } else if (ringing && tick) {
    sound("alarm");
  }
}

// ------------------------------------------------------------------ events

static void on_event(const pet::Event& e) {
  using pet::EventType;
  char buf[160];
  switch (e.type) {
    case EventType::LevelUp:
      std::snprintf(buf, sizeof buf, "Level up! Now level %d", e.value);
      toast(buf);
      sound("fanfare");
      break;
    case EventType::QuestDone:
      std::snprintf(buf, sizeof buf, "Quest done: %s", e.text.c_str());
      toast(buf);
      sound("reward");
      break;
    case EventType::PerfectDay:
      std::snprintf(buf, sizeof buf, "PERFECT DAY! +%d bonus coins", e.value);
      toast(buf);
      sound("fanfare");
      break;
    case EventType::StreakFreezeEarned: toast("Streak freeze earned"); break;
    case EventType::StreakFreezeUsed: toast("A streak freeze saved your streak"); break;
    case EventType::WeightMilestone:
      std::snprintf(buf, sizeof buf, "Milestone: %d kg lost!", e.value);
      toast(buf);
      sound("fanfare");
      break;
    case EventType::NewBestShape: toast("New best shape!"); break;
    case EventType::StageChanged: toast("Your cat's body is changing..."); break;
    case EventType::PlanWeekMet:
      std::snprintf(buf, sizeof buf, "Plan week %d on target!", e.value);
      toast(buf);
      sound("fanfare");
      break;
    case EventType::BossDefeated:
      std::snprintf(buf, sizeof buf, "You beat the %s!", e.text.c_str());
      toast(buf);
      sound("fanfare");
      break;
    case EventType::NewBoss:
      std::snprintf(buf, sizeof buf, "A %s appeared!", e.text.c_str());
      toast(buf);
      break;
    case EventType::VitaminDue:
      std::snprintf(buf, sizeof buf, "Time for your %s", e.text.c_str());
      toast(buf);
      sound("remind");
      break;
    case EventType::TaskDue:
      std::snprintf(buf, sizeof buf, "Due now: %s", e.text.c_str());
      toast(buf);
      sound("remind");
      break;
    case EventType::WeighInDue:
      toast("Weigh-in due! Step on the scale");
      sound("remind");
      break;
    case EventType::ActivityStarted: sound("start"); break;
    case EventType::ActivityLogged:
      std::snprintf(buf, sizeof buf, "%s: %d min saved", e.text.c_str(), e.value);
      toast(buf);
      sound("reward");
      break;
    case EventType::ActivityDiscarded: toast("Activity discarded"); break;
    case EventType::ActivityTooShort: toast("Under a minute - not saved"); break;
    case EventType::ActivityCapped:
      toast("4 hours! Timer paused - finish when you're ready");
      sound("remind");
      break;
    case EventType::FocusDone:
      std::snprintf(buf, sizeof buf, "Back from the expedition with %d coins", e.value);
      toast(buf);
      sound("reward");
      break;
    case EventType::FocusFailed:
      toast("Expedition cut short - no loot");
      sound("sad");
      break;
    case EventType::FocusStarted:
      std::snprintf(buf, sizeof buf, "Off on a %d min expedition", e.value);
      toast(buf);
      break;
    case EventType::Drank: sound("drink"); break;
    case EventType::PillTaken: sound("pill"); break;
    case EventType::TaskDone:
    case EventType::WeightLogged: sound("reward"); break;
    default: break;
  }
  home_event(e);
}

void pump() {
  for (const pet::Event& e : g_game->take_events()) on_event(e);
  refresh();
}

void after_action() { pump(); }

static int current_row() {
  lv_obj_t* tile = lv_tileview_get_tile_active(g_tileview);
  return tile ? lv_obj_get_y(tile) / kScreen : 0;
}

void refresh() {
  if (!g_ready) return;
  int page = current_page();
  home_refresh();
  pages_refresh(page, current_row());
  overlays_refresh();
  alarm_overlay_refresh();
  alarm_sound_update(false);
  for (int i = 0; i < kPageCount; i++) lv_obj_set_style_bg_opa(g_dots[i], i == page ? LV_OPA_COVER : LV_OPA_30, 0);
}

static void alarm_sound_timer(lv_timer_t*) { alarm_sound_update(true); }

// ------------------------------------------------------------------ motion

void on_motion(hal::Motion m) {
  pet::Time t = now();
  switch (m) {
    case hal::Motion::Shake: g_game->play(t); break;
    case hal::Motion::DeskTap: {
      g_game->drink(t);
      toast_undo("Tap! Glass of water logged", [] { game().undo_drink(now()); });
      break;
    }
    case hal::Motion::FaceDown: g_game->focus_start(t); break;
    case hal::Motion::PickUp: g_game->focus_abort(t); break;
  }
  pump();
}

// ------------------------------------------------------------------ navigation

int current_page() {
  lv_obj_t* tile = lv_tileview_get_tile_active(g_tileview);
  return tile ? lv_obj_get_x(tile) / kScreen : kPageHome;
}

bool on_home() { return current_page() == kPageHome && !overlay_open(); }

void go_page(int page, int row) {
  overlays_close();
  lv_tileview_set_tile_by_index(g_tileview, (uint32_t)page, (uint32_t)row, LV_ANIM_ON);
  refresh();
}

void go_home() {
  if (overlay_open()) overlays_close();
  if (current_page() != kPageHome || current_row() != 0) go_page(kPageHome);
}

static void page_changed(lv_event_t*) { refresh(); }

void init(pet::Game* game, hal::Platform* hw) {
  g_game = game;
  g_hw = hw;

  lv_obj_t* scr = lv_screen_active();
  lv_obj_set_style_bg_color(scr, col::bg(), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  g_tileview = lv_tileview_create(scr);
  lv_obj_set_size(g_tileview, kScreen, kScreen);
  lv_obj_set_style_bg_color(g_tileview, col::bg(), 0);
  lv_obj_set_scrollbar_mode(g_tileview, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_event_cb(g_tileview, page_changed, LV_EVENT_VALUE_CHANGED, nullptr);

  pages_create(g_tileview);
  lv_obj_t* home = lv_tileview_add_tile(g_tileview, kPageHome, 0, LV_DIR_HOR);
  home_create(home);
  lv_tileview_set_tile_by_index(g_tileview, kPageHome, 0, LV_ANIM_OFF);

  // Page dots in the gap at the bottom of the ring: orange = doing, pink = home, grey = settings.
  lv_obj_t* dots = lv_obj_create(scr);
  lv_obj_remove_style_all(dots);
  lv_obj_set_size(dots, LV_SIZE_CONTENT, 10);
  lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(dots, 8, 0);
  lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, -22);
  lv_obj_remove_flag(dots, LV_OBJ_FLAG_CLICKABLE);
  for (int i = 0; i < kPageCount; i++) {
    g_dots[i] = lv_obj_create(dots);
    lv_obj_remove_style_all(g_dots[i]);
    lv_obj_set_size(g_dots[i], 8, 8);
    lv_obj_set_style_radius(g_dots[i], 4, 0);
    lv_color_t c = i < kPageHome ? col::activity() : i == kPageHome ? col::pink() : col::dim();
    lv_obj_set_style_bg_color(g_dots[i], c, 0);
    lv_obj_set_style_bg_opa(g_dots[i], LV_OPA_30, 0);
  }

  overlays_create();
  alarm_overlay_create();
  toast_create();

  lv_timer_create(toast_timer, 100, nullptr);
  lv_timer_create(alarm_sound_timer, 1200, nullptr);
  g_ready = true;
  refresh();
}

}  // namespace ui
