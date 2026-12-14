// Full-screen overlays opened from a page: the Progress sheet (from Home) and
// New task (from Tasks, by voice). Both sit on lv_layer_top above the tileview.
#include <algorithm>
#include <cstdio>
#include <string>

#include "core/balance.hpp"
#include "core/task_parse.hpp"
#include "ui/ui.hpp"

namespace ui {

namespace B = pet::balance;

// ================================================================== Progress sheet

constexpr uint32_t kProgressAutoCloseMs = 15000;

static struct {
  lv_obj_t *root, *level, *xp_bar, *xp, *line, *today, *quests[3], *boss_name, *boss_bar, *bond;
  uint32_t opened_at = 0;
} prog;

static const char* const kLife[] = {"Kitten", "Young cat", "Adult", "Wise elder"};

static void prog_close(lv_event_t*) {
  show(prog.root, false);
  refresh();
}

static void prog_create() {
  lv_obj_t* t = prog.root = overlay("progress");
  lv_obj_add_event_cb(t, prog_close, LV_EVENT_CLICKED, nullptr);

  prog.level = label(t, &lv_font_montserrat_28, col::gold());
  lv_obj_align(prog.level, LV_ALIGN_TOP_MID, 0, 36);
  prog.xp_bar = bar(t, 240, 12, col::gold());
  lv_obj_align(prog.xp_bar, LV_ALIGN_TOP_MID, 0, 76);
  prog.xp = label(t, &lv_font_montserrat_14, col::dim());
  lv_obj_align(prog.xp, LV_ALIGN_TOP_MID, 0, 92);
  prog.line = label(t, &lv_font_montserrat_16, col::text());
  lv_obj_align(prog.line, LV_ALIGN_TOP_MID, 0, 114);
  prog.today = label(t, &lv_font_montserrat_14, col::dim());
  lv_obj_align(prog.today, LV_ALIGN_TOP_MID, 0, 138);

  lv_obj_t* qh = label(t, &lv_font_montserrat_16, col::pink(), "Daily quests");
  lv_obj_align(qh, LV_ALIGN_TOP_MID, 0, 166);
  for (int i = 0; i < 3; i++) {
    prog.quests[i] = label(t, &lv_font_montserrat_16, col::text());
    lv_obj_align(prog.quests[i], LV_ALIGN_TOP_MID, 0, 190 + i * 24);
  }

  lv_obj_t* disc = backdrop(t, 84);
  lv_obj_align(disc, LV_ALIGN_TOP_LEFT, 88, 268);
  lv_obj_t* boss = sprite(t, "boss_blob", 2);
  lv_obj_align(boss, LV_ALIGN_TOP_LEFT, 98, 278);
  prog.boss_name = label(t, &lv_font_montserrat_16, col::text());
  lv_obj_set_style_text_align(prog.boss_name, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(prog.boss_name, LV_ALIGN_TOP_LEFT, 190, 268);
  prog.boss_bar = bar(t, 170, 12, col::alert());
  lv_obj_align(prog.boss_bar, LV_ALIGN_TOP_LEFT, 190, 336);

  prog.bond = label(t, &lv_font_montserrat_14, col::dim());
  lv_obj_align(prog.bond, LV_ALIGN_TOP_MID, 0, 364);
  lv_obj_t* hint = label(t, &lv_font_montserrat_14, col::pink(), "Tap to close");
  lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 390);
}

static void prog_refresh() {
  if (lv_obj_has_flag(prog.root, LV_OBJ_FLAG_HIDDEN)) return;
  if (lv_tick_elaps(prog.opened_at) > kProgressAutoCloseMs) {
    show(prog.root, false);
    return;
  }
  pet::Game& g = game();
  pet::Time t = now();
  int d = pet::day_of(t);
  const pet::DayLog& l = g.day(d);
  set_text(prog.level, "Level %d", g.st.level);
  lv_bar_set_value(prog.xp_bar, 100 * g.st.xp / std::max(1, g.xp_for_next_level()), LV_ANIM_OFF);
  set_text(prog.xp, "%d / %d XP", g.st.xp, g.xp_for_next_level());
  set_text(prog.line, "%d coin%s  -  streak %d  -  %d freeze%s", g.st.coins, g.st.coins == 1 ? "" : "s",
           g.st.streaks.overall, g.st.streaks.freezes, g.st.streaks.freezes == 1 ? "" : "s");
  auto today_tasks = g.tasks_today(t);
  int tasks_done = 0;
  for (auto* task : today_tasks) tasks_done += task->done_day == d;
  set_text(prog.today, "Today: %d/%d water  -  %d/%d pills  -  %d/%d min  -  %d/%d tasks", l.glasses(),
           g.st.water_goal, g.vitamins_taken(t), (int)g.st.vitamins.size(), g.active_minutes_today(t),
           g.st.activity_goal, tasks_done, (int)today_tasks.size());
  auto qs = g.quests(t);
  for (int i = 0; i < 3; i++) {
    if (i >= (int)qs.size()) {
      set_text(prog.quests[i], "");
      continue;
    }
    set_text(prog.quests[i], "%s %s", qs[i].done ? LV_SYMBOL_OK : "-", qs[i].text);
    lv_obj_set_style_text_color(prog.quests[i], qs[i].done ? col::vitamins() : col::text(), 0);
  }
  const pet::Boss& b = g.st.boss;
  if (b.hp > 0) set_text(prog.boss_name, "Weekly boss\n%s\n%d / %d HP", pet::boss_name(b.week), b.hp, b.max_hp);
  else set_text(prog.boss_name, "Weekly boss\n%s\nDefeated!", pet::boss_name(b.week));
  lv_bar_set_value(prog.boss_bar, b.max_hp ? 100 * b.hp / b.max_hp : 0, LV_ANIM_OFF);
  set_text(prog.bond, "%s  -  bond level %d  -  best streak %d", kLife[(int)g.life_stage(t)], g.bond_level(),
           g.st.streaks.best_overall);
}

void progress_open() {
  overlays_close();
  prog.opened_at = lv_tick_get();
  show(prog.root, true);
  lv_obj_move_foreground(prog.root);
  sound("tap");
  refresh();
}

// ================================================================== New task (voice)

static struct {
  lv_obj_t *root, *listen, *review;
  lv_obj_t *mic, *mic_label, *hint;
  lv_obj_t *heard, *title, *day_chip, *time_chip;
  bool recording = false;
  std::string transcript;
  pet::ParsedTask parsed;
  int day_choice = 0;  // 0 today, 1 tomorrow, 2 no date
} nt;

static const char* const kDayChoices[] = {"Today", "Tomorrow", "No date"};

static void nt_set_listening(bool listening) {
  show(nt.listen, listening);
  show(nt.review, !listening);
}

static void nt_mic(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    nt.recording = true;
    hw().speech_begin();
    sound("tap");
    refresh();
    return;
  }
  if (!nt.recording) return;  // RELEASED and PRESS_LOST both end a recording
  nt.recording = false;
  std::string text;
  if (!hw().speech_end(text) || text.empty()) {
    toast("Didn't catch that - hold and speak");
    refresh();
    return;
  }
  nt.transcript = text;
  nt.parsed = pet::parse_task(text);
  if (nt.parsed.title.empty()) nt.parsed.title = text;
  nt.day_choice = nt.parsed.day_offset == 1 ? 1 : (nt.parsed.day_offset == 0 || nt.parsed.minute >= 0) ? 0 : 2;
  nt_set_listening(false);
  refresh();
}

static void nt_day(lv_event_t*) {
  nt.day_choice = (nt.day_choice + 1) % 3;
  refresh();
}

static void nt_time(lv_event_t*) {
  nt.parsed.minute = -1;  // tap clears the time; say it again to set one
  refresh();
}

static void nt_retry(lv_event_t*) {
  nt_set_listening(true);
  refresh();
}

static void nt_save(lv_event_t*) {
  pet::Time t = now();
  int day = nt.day_choice == 2 ? -1 : pet::day_of(t) + nt.day_choice;
  int minute = nt.parsed.minute;
  if (minute >= 0 && minute < B::kDayStartHour * 60) minute += 24 * 60;  // after midnight belongs to the same day
  game().add_task(nt.parsed.title, day, minute);
  show(nt.root, false);
  toast(nt.day_choice == 1 ? "Task added for tomorrow" : "Task added");
  sound("reward");
  after_action();
}

static void nt_close(lv_event_t*) {
  if (nt.recording) {
    std::string ignored;
    hw().speech_end(ignored);
    nt.recording = false;
  }
  show(nt.root, false);
  refresh();
}

// A small microphone drawn from shapes (the built-in symbol font has no mic).
static lv_obj_t* mic_icon(lv_obj_t* parent, lv_color_t c) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, 40, 54);
  lv_obj_remove_flag(box, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  auto rect = [&](int w, int h, int x, int y, int radius) {
    lv_obj_t* r = lv_obj_create(box);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, w, h);
    lv_obj_set_style_radius(r, radius, 0);
    lv_obj_set_style_bg_color(r, c, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_align(r, LV_ALIGN_TOP_MID, x, y);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_CLICKABLE);
  };
  rect(18, 32, 0, 0, 9);   // capsule
  rect(4, 9, 0, 42, 0);    // stem
  rect(20, 4, 0, 50, 2);   // base
  lv_obj_t* a = lv_arc_create(box);  // the cradle around the capsule
  lv_obj_set_size(a, 34, 34);
  lv_obj_align(a, LV_ALIGN_TOP_MID, 0, 10);
  lv_arc_set_bg_angles(a, 0, 180);
  lv_obj_remove_style(a, nullptr, LV_PART_KNOB);
  lv_obj_remove_style(a, nullptr, LV_PART_INDICATOR);
  lv_obj_set_style_arc_width(a, 4, LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, c, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(a, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
  return box;
}

static lv_obj_t* layer(lv_obj_t* parent) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, kScreen, kScreen);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

static void nt_create() {
  lv_obj_t* r = nt.root = overlay("newtask");
  page_title(r, "New task");

  // Listening: one big push-to-talk button.
  nt.listen = layer(r);
  nt.mic = lv_button_create(nt.listen);
  lv_obj_set_size(nt.mic, 150, 150);
  lv_obj_set_style_radius(nt.mic, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(nt.mic, col::tasks(), 0);
  lv_obj_set_style_bg_color(nt.mic, col::alert(), LV_STATE_PRESSED);
  lv_obj_set_style_shadow_width(nt.mic, 0, 0);
  lv_obj_align(nt.mic, LV_ALIGN_CENTER, 0, -10);
  lv_obj_remove_flag(nt.mic, LV_OBJ_FLAG_SCROLL_CHAIN);  // a long hold must not turn into a swipe
  lv_obj_t* icon = mic_icon(nt.mic, col::ink());
  lv_obj_align(icon, LV_ALIGN_CENTER, 0, -18);
  nt.mic_label = label(nt.mic, &lv_font_montserrat_16, col::ink(), "Hold to talk");
  lv_obj_align(nt.mic_label, LV_ALIGN_CENTER, 0, 34);
  lv_obj_add_event_cb(nt.mic, nt_mic, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(nt.mic, nt_mic, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(nt.mic, nt_mic, LV_EVENT_PRESS_LOST, nullptr);
  nt.hint = label(nt.listen, &lv_font_montserrat_14, col::dim(), "e.g. \"Call mum tomorrow at five\"");
  lv_obj_align(nt.hint, LV_ALIGN_CENTER, 0, 96);

  // Review: what was heard, what will be saved, and chips to fix the day/time.
  nt.review = layer(r);
  nt.heard = label(nt.review, &lv_font_montserrat_14, col::dim());
  lv_label_set_long_mode(nt.heard, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(nt.heard, 320);
  lv_obj_align(nt.heard, LV_ALIGN_TOP_MID, 0, 84);
  nt.title = label(nt.review, &lv_font_montserrat_28, col::text());
  lv_label_set_long_mode(nt.title, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(nt.title, 340);
  lv_obj_align(nt.title, LV_ALIGN_CENTER, 0, -50);
  nt.day_chip = button(nt.review, "", col::tasks(), 150, 44);
  lv_obj_align(nt.day_chip, LV_ALIGN_CENTER, -80, 24);
  lv_obj_add_event_cb(nt.day_chip, nt_day, LV_EVENT_CLICKED, nullptr);
  nt.time_chip = button(nt.review, "", col::tasks(), 150, 44);
  lv_obj_align(nt.time_chip, LV_ALIGN_CENTER, 80, 24);
  lv_obj_add_event_cb(nt.time_chip, nt_time, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* retry = button(nt.review, LV_SYMBOL_REFRESH " Retry", col::tasks(), 140, 52);
  lv_obj_align(retry, LV_ALIGN_CENTER, -76, 96);
  lv_obj_add_event_cb(retry, nt_retry, LV_EVENT_CLICKED, nullptr);
  lv_obj_t* save = button(nt.review, LV_SYMBOL_OK " Save", col::vitamins(), 140, 52);
  button_fill(save, col::vitamins(), col::ink());
  lv_obj_align(save, LV_ALIGN_CENTER, 76, 96);
  lv_obj_add_event_cb(save, nt_save, LV_EVENT_CLICKED, nullptr);

  lv_obj_t* close = button(r, LV_SYMBOL_CLOSE, col::dim(), 52, 52);
  lv_obj_align(close, LV_ALIGN_BOTTOM_MID, 0, -46);
  lv_obj_add_event_cb(close, nt_close, LV_EVENT_CLICKED, nullptr);
}

static void nt_refresh() {
  if (lv_obj_has_flag(nt.root, LV_OBJ_FLAG_HIDDEN)) return;
  set_text(nt.mic_label, nt.recording ? "Listening..." : "Hold to talk");
  set_text(nt.heard, "Heard: \"%s\"", nt.transcript.c_str());
  set_text(nt.title, "%s", nt.parsed.title.c_str());
  set_text(lv_obj_get_child(nt.day_chip, 0), "%s", kDayChoices[nt.day_choice]);
  if (nt.parsed.minute >= 0) set_text(lv_obj_get_child(nt.time_chip, 0), "%s  " LV_SYMBOL_CLOSE, clock_text(nt.parsed.minute));
  else set_text(lv_obj_get_child(nt.time_chip, 0), "No time");
}

void newtask_open() {
  overlays_close();
  nt.recording = false;
  nt.transcript.clear();
  nt.parsed = {};
  nt_set_listening(true);
  show(nt.root, true);
  lv_obj_move_foreground(nt.root);
  refresh();
}

// ================================================================== registry

void overlays_create() {
  prog_create();
  nt_create();
}

void overlays_refresh() {
  prog_refresh();
  nt_refresh();
}

bool overlay_open() {
  if (!prog.root) return false;
  return !lv_obj_has_flag(prog.root, LV_OBJ_FLAG_HIDDEN) || !lv_obj_has_flag(nt.root, LV_OBJ_FLAG_HIDDEN);
}

void overlays_close() {
  if (!prog.root) return;
  show(prog.root, false);
  if (!lv_obj_has_flag(nt.root, LV_OBJ_FLAG_HIDDEN)) nt_close(nullptr);
}

}  // namespace ui
