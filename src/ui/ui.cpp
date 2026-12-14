#include "ui/ui.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>

#include "sprites.h"

namespace ui {

static pet::Game* g_game = nullptr;
static hal::Platform* g_hw = nullptr;
static lv_obj_t* g_tileview = nullptr;
static lv_obj_t* g_dots[16];
static int g_page_count = 0;
static lv_obj_t* g_toast = nullptr;
static std::deque<std::string> g_toast_queue;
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
  lv_obj_set_style_bg_color(b, color, LV_STATE_PRESSED);
  lv_obj_t* l = label(b, &lv_font_montserrat_16, col::text(), text);
  lv_obj_center(l);
  return b;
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

lv_obj_t* page_ring(lv_obj_t* parent, lv_color_t color) {
  return ring(parent, kScreen - 16, 12, 115, 115 + 310, color);
}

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

// ------------------------------------------------------------------ toast

static void toast_show_next() {
  if (g_toast_queue.empty()) {
    lv_obj_add_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_label_set_text(g_toast, g_toast_queue.front().c_str());
  g_toast_queue.pop_front();
  lv_obj_remove_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
  g_toast_until = lv_tick_get() + 2600;
}

void toast(const char* text) {
  g_toast_queue.emplace_back(text);
  if (lv_obj_has_flag(g_toast, LV_OBJ_FLAG_HIDDEN)) toast_show_next();
}

static void toast_timer(lv_timer_t*) {
  if (!lv_obj_has_flag(g_toast, LV_OBJ_FLAG_HIDDEN) && lv_tick_get() >= g_toast_until)
    toast_show_next();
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
};

void sound(const char* name) {
  for (const Sound& s : kSounds) {
    if (std::strcmp(s.name, name) != 0) continue;
    for (const Note& n : s.notes) {
      if (n.ms == 0) break;
      g_hw->tone(n.hz, n.ms);
    }
    return;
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
    case EventType::FocusDone:
      std::snprintf(buf, sizeof buf, "Back from the expedition with %d coins", e.value);
      toast(buf);
      sound("reward");
      break;
    case EventType::FocusFailed:
      toast("Expedition cut short - no loot");
      sound("sad");
      break;
    case EventType::FocusStarted: toast("Off on a 25 min expedition"); break;
    case EventType::Drank: sound("drink"); break;
    case EventType::PillTaken: sound("pill"); break;
    case EventType::ActivityLogged:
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

void refresh() {
  home_refresh();
  pages_refresh();
  alarm_overlay_refresh();
  int page = current_page();
  for (int i = 0; i < g_page_count; i++)
    lv_obj_set_style_bg_opa(g_dots[i], i == page ? LV_OPA_COVER : LV_OPA_30, 0);
}

static void alarm_sound_timer(lv_timer_t*) {
  if (g_game->st.alarm.ringing) sound("alarm");
}

// ------------------------------------------------------------------ motion

void on_motion(hal::Motion m) {
  pet::Time t = now();
  switch (m) {
    case hal::Motion::Shake:
      g_game->play(t);
      break;
    case hal::Motion::DeskTap:
      g_game->drink(t);
      toast("Tap! One glass of water logged");
      break;
    case hal::Motion::FaceDown:
      g_game->focus_start(t);
      break;
    case hal::Motion::PickUp:
      g_game->focus_abort(t);
      break;
  }
  pump();
}

// ------------------------------------------------------------------ pages

int current_page() {
  lv_obj_t* tile = lv_tileview_get_tile_active(g_tileview);
  return tile ? lv_obj_get_x(tile) / kScreen : 0;
}

void go_home() {
  if (current_page() != 0) lv_tileview_set_tile_by_index(g_tileview, 0, 0, LV_ANIM_ON);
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

  home_create(lv_tileview_add_tile(g_tileview, 0, 0, LV_DIR_RIGHT));
  pages_create(g_tileview);
  g_page_count = (int)lv_obj_get_child_count(g_tileview);

  // Page indicator dots in the gap at the bottom of the ring.
  lv_obj_t* dots = lv_obj_create(scr);
  lv_obj_remove_style_all(dots);
  lv_obj_set_size(dots, LV_SIZE_CONTENT, 10);
  lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(dots, 8, 0);
  lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, -22);
  lv_obj_remove_flag(dots, LV_OBJ_FLAG_CLICKABLE);
  for (int i = 0; i < g_page_count && i < 16; i++) {
    g_dots[i] = lv_obj_create(dots);
    lv_obj_remove_style_all(g_dots[i]);
    lv_obj_set_size(g_dots[i], 8, 8);
    lv_obj_set_style_radius(g_dots[i], 4, 0);
    lv_obj_set_style_bg_color(g_dots[i], col::pink(), 0);
    lv_obj_set_style_bg_opa(g_dots[i], LV_OPA_30, 0);
  }

  alarm_overlay_create();

  g_toast = label(lv_layer_top(), &lv_font_montserrat_16, lv_color_hex(0x000000));
  lv_obj_set_width(g_toast, 300);
  lv_label_set_long_mode(g_toast, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_bg_color(g_toast, col::pink(), 0);
  lv_obj_set_style_bg_opa(g_toast, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(g_toast, 14, 0);
  lv_obj_set_style_pad_all(g_toast, 10, 0);
  lv_obj_align(g_toast, LV_ALIGN_TOP_MID, 0, 40);  // over the clock/title, never over the cat
  lv_obj_add_flag(g_toast, LV_OBJ_FLAG_HIDDEN);

  lv_timer_create(toast_timer, 100, nullptr);
  lv_timer_create(alarm_sound_timer, 1200, nullptr);
  refresh();
}

}  // namespace ui
