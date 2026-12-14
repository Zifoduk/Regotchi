// Tracker pages reached by swiping left from the home screen, plus the alarm overlay.
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "core/balance.hpp"
#include "ui/ui.hpp"

namespace ui {

namespace B = pet::balance;

static lv_obj_t* add_tile(lv_obj_t* tv, int index, bool last) {
  lv_obj_t* t = lv_tileview_add_tile(tv, index, 0, last ? LV_DIR_LEFT : LV_DIR_HOR);
  lv_obj_remove_flag(t, LV_OBJ_FLAG_SCROLLABLE);
  return t;
}

static int ptr_int(lv_event_t* e) { return (int)(intptr_t)lv_event_get_user_data(e); }

// ================================================================== Water

static struct {
  lv_obj_t *ring, *count, *sub;
} water;

static void water_tap(lv_event_t*) {
  game().drink(now());
  after_action();
}
static void water_undo(lv_event_t*) {
  if (game().undo_drink(now())) toast("Removed the last glass");
  after_action();
}

static void water_create(lv_obj_t* t) {
  water.ring = page_ring(t, col::water());
  page_title(t, "Water");
  lv_obj_t* disc = backdrop(t, 170);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, -40);
  lv_obj_t* glass = sprite(t, "icon_glass", 4);
  lv_obj_align(glass, LV_ALIGN_CENTER, 0, -40);
  lv_obj_add_flag(glass, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(glass, water_tap, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(glass, water_undo, LV_EVENT_LONG_PRESSED, nullptr);
  water.count = label(t, &lv_font_montserrat_48, col::text(), "");
  lv_obj_align(water.count, LV_ALIGN_CENTER, 0, 70);
  water.sub = label(t, &lv_font_montserrat_16, col::dim(), "");
  lv_obj_align(water.sub, LV_ALIGN_CENTER, 0, 115);
  lv_obj_t* hint = label(t, &lv_font_montserrat_14, col::dim(), "Tap the glass to drink\nHold to undo");
  lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -58);
}

static void water_refresh() {
  pet::Game& g = game();
  const pet::DayLog& l = g.day(pet::day_of(now()));
  int pct = 100 * l.glasses() / g.st.water_goal;
  lv_arc_set_value(water.ring, pct > 100 ? 100 : pct);
  set_text(water.count, "%d / %d", l.glasses(), g.st.water_goal);
  set_text(water.sub, "glasses  -  %.2f L  -  streak %d", l.glasses() * 0.25, g.st.streaks.water);
}

// ================================================================== Vitamins

static struct {
  lv_obj_t* buttons[3];
  lv_obj_t* labels[3];
  lv_obj_t* info;
} vit;

static void vit_tap(lv_event_t* e) {
  game().take_vitamin(ptr_int(e), now());
  after_action();
}

static void vit_create(lv_obj_t* t) {
  page_title(t, "Vitamins");
  lv_obj_t* disc = backdrop(t, 120);
  lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 78);
  lv_obj_t* icon = sprite(t, "icon_pill", 3);
  lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 90);
  for (int i = 0; i < 3; i++) {
    vit.buttons[i] = button(t, "", col::vitamins(), 300, 58);
    lv_obj_set_style_radius(vit.buttons[i], 18, 0);
    lv_obj_align(vit.buttons[i], LV_ALIGN_CENTER, 0, 10 + i * 62);
    vit.labels[i] = lv_obj_get_child(vit.buttons[i], 0);
    lv_obj_add_event_cb(vit.buttons[i], vit_tap, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  vit.info = label(t, &lv_font_montserrat_16, col::dim(), "");
  lv_obj_align(vit.info, LV_ALIGN_BOTTOM_MID, 0, -64);
}

static void vit_refresh() {
  pet::Game& g = game();
  const pet::DayLog& l = g.day(pet::day_of(now()));
  for (int i = 0; i < 3; i++) {
    if (i >= (int)g.st.vitamins.size()) {
      lv_obj_add_flag(vit.buttons[i], LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    lv_obj_remove_flag(vit.buttons[i], LV_OBJ_FLAG_HIDDEN);
    const pet::Vitamin& v = g.st.vitamins[i];
    int taken = i < (int)l.vit_minutes.size() ? l.vit_minutes[i] : -1;
    if (taken >= 0) {
      set_text(vit.labels[i], LV_SYMBOL_OK "  %s\nTaken at %02d:%02d", v.name.c_str(), (taken / 60) % 24, taken % 60);
      lv_obj_set_style_bg_color(vit.buttons[i], lv_color_mix(col::vitamins(), col::panel(), 80), 0);
    } else {
      set_text(vit.labels[i], "%s  %02d:%02d\nTap when taken", v.name.c_str(), v.minute / 60, v.minute % 60);
      lv_obj_set_style_bg_color(vit.buttons[i], col::panel(), 0);
    }
  }
  set_text(vit.info, "Health %d%%  -  streak %d days", g.stats(now()).health, g.st.streaks.vitamins);
}

// ================================================================== Activity

static struct {
  lv_obj_t *ring, *today, *info;
} act;

static void act_tap(lv_event_t* e) {
  game().log_activity(ptr_int(e), now());
  after_action();
}

static void act_create(lv_obj_t* t) {
  act.ring = page_ring(t, col::activity());
  page_title(t, "Activity");
  lv_obj_t* disc = backdrop(t, 64);
  lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 80);
  lv_obj_t* icon = sprite(t, "icon_dumbbell", 2);
  lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 96);
  act.today = label(t, &lv_font_montserrat_28, col::text(), "");
  lv_obj_align(act.today, LV_ALIGN_CENTER, 0, -60);
  for (int i = 0; i < pet::kActivityPresetCount && i < 4; i++) {
    char text[32];
    std::snprintf(text, sizeof text, "%s\n%d min", pet::kActivityPresets[i].name, pet::kActivityPresets[i].minutes);
    lv_obj_t* b = button(t, text, col::activity(), 136, 64);
    lv_obj_set_style_radius(b, 18, 0);
    lv_obj_align(b, LV_ALIGN_CENTER, (i % 2) ? 72 : -72, 10 + (i / 2) * 74);
    lv_obj_add_event_cb(b, act_tap, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  act.info = label(t, &lv_font_montserrat_14, col::dim(), "");
  lv_obj_align(act.info, LV_ALIGN_BOTTOM_MID, 0, -64);
}

static void act_refresh() {
  pet::Game& g = game();
  const pet::DayLog& l = g.day(pet::day_of(now()));
  int pct = 100 * l.active_minutes / g.st.activity_goal;
  lv_arc_set_value(act.ring, pct > 100 ? 100 : pct);
  set_text(act.today, "%d / %d min", l.active_minutes, g.st.activity_goal);
  set_text(act.info, "Energy %d%%  -  streak %d days", g.stats(now()).energy, g.st.streaks.activity);
}

// ================================================================== Weight

static struct {
  lv_obj_t *value, *info, *banner;
  float edit = 0;
  bool touched = false;
} wt;

static void wt_step(lv_event_t* e) {
  if (wt.edit <= 0) wt.edit = 70.f;
  wt.edit += ptr_int(e) * 0.1f;
  wt.edit = std::round(wt.edit * 10.f) / 10.f;
  wt.touched = true;
  refresh();
}

static void wt_save(lv_event_t*) {
  if (wt.edit <= 0) return;
  game().log_weight(wt.edit, now());
  wt.touched = false;
  toast("Weight logged");
  after_action();
}

static void wt_create(lv_obj_t* t) {
  page_title(t, "Weight");
  wt.value = label(t, &lv_font_montserrat_48, col::text(), "");
  lv_obj_align(wt.value, LV_ALIGN_CENTER, 0, -95);
  lv_obj_t* unit = label(t, &lv_font_montserrat_16, col::dim(), "kg");
  lv_obj_align(unit, LV_ALIGN_CENTER, 0, -55);
  for (int s = -1; s <= 1; s += 2) {
    lv_obj_t* b = button(t, s < 0 ? LV_SYMBOL_MINUS : LV_SYMBOL_PLUS, col::accent(), 64, 64);
    lv_obj_align(b, LV_ALIGN_CENTER, s * 135, -90);
    lv_obj_add_event_cb(b, wt_step, LV_EVENT_CLICKED, (void*)(intptr_t)s);
    lv_obj_add_event_cb(b, wt_step, LV_EVENT_LONG_PRESSED_REPEAT, (void*)(intptr_t)s);
  }
  lv_obj_t* save = button(t, "Log weight", col::accent(), 170, 50);
  lv_obj_align(save, LV_ALIGN_CENTER, 0, -5);
  lv_obj_add_event_cb(save, wt_save, LV_EVENT_CLICKED, nullptr);
  wt.banner = label(t, &lv_font_montserrat_16, col::alert(), "");
  lv_obj_align(wt.banner, LV_ALIGN_CENTER, 0, 45);
  wt.info = label(t, &lv_font_montserrat_16, col::dim(), "");
  lv_obj_align(wt.info, LV_ALIGN_CENTER, 0, 115);
}

static void wt_refresh() {
  pet::WeightInfo w = game().weight(now());
  if (!wt.touched) wt.edit = w.has_data ? w.latest : 70.f;
  set_text(wt.value, "%.1f", wt.edit);
  if (!w.has_data) {
    set_text(wt.banner, "First weigh-in needed");
    set_text(wt.info, "Your cat's body follows your\n7-day average weight.");
    return;
  }
  bool today = game().day(pet::day_of(now())).weighed;
  if (w.weigh_in_due) {
    lv_obj_set_style_text_color(wt.banner, col::alert(), 0);
    set_text(wt.banner, "Weigh-in due! (%d days)", w.days_since);
  } else {
    lv_obj_set_style_text_color(wt.banner, col::vitamins(), 0);
    set_text(wt.banner, today ? LV_SYMBOL_OK " Logged today" : "Next weigh-in in %d days",
             B::kWeighInIntervalDays - w.days_since);
  }
  set_text(wt.info, "7-day avg %.1f kg  -  lost %.1f kg\nGoal %.1f kg  -  best %.1f kg\nBody stage %d / %d",
           w.avg7, w.lost, w.goal, w.best_avg, w.shown_stage + 1, B::kBodyStages);
}

// ================================================================== Tasks

static struct {
  lv_obj_t* buttons[B::kMaxTasksShown];
  lv_obj_t* labels[B::kMaxTasksShown];
  int ids[B::kMaxTasksShown];
  lv_obj_t *summary, *empty;
} tasks;

static void task_tap(lv_event_t* e) {
  int id = tasks.ids[ptr_int(e)];
  if (id > 0) game().complete_task(id, now());
  after_action();
}

static void tasks_create(lv_obj_t* t) {
  page_title(t, "Tasks");
  tasks.summary = label(t, &lv_font_montserrat_16, col::dim(), "");
  lv_obj_align(tasks.summary, LV_ALIGN_TOP_MID, 0, 76);
  for (int i = 0; i < B::kMaxTasksShown; i++) {
    tasks.buttons[i] = button(t, "", col::tasks(), 330, 50);
    lv_obj_set_style_radius(tasks.buttons[i], 14, 0);
    lv_obj_align(tasks.buttons[i], LV_ALIGN_TOP_MID, 0, 110 + i * 58);
    tasks.labels[i] = lv_obj_get_child(tasks.buttons[i], 0);
    lv_label_set_long_mode(tasks.labels[i], LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(tasks.labels[i], 300);
    lv_obj_set_style_text_align(tasks.labels[i], LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_add_event_cb(tasks.buttons[i], task_tap, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  tasks.empty = label(t, &lv_font_montserrat_16, col::dim(),
                      "No tasks for today.\n\nAdd them from the\ncompanion web page.");
  lv_obj_center(tasks.empty);
}

static void tasks_refresh() {
  pet::Time t = now();
  int d = pet::day_of(t);
  auto list = game().tasks_today(t);
  int done = 0;
  for (auto* task : list) done += task->done_day == d;
  set_text(tasks.summary, "%d of %d done", done, (int)list.size());
  if (list.empty()) lv_obj_remove_flag(tasks.empty, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(tasks.empty, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < B::kMaxTasksShown; i++) {
    if (i >= (int)list.size()) {
      lv_obj_add_flag(tasks.buttons[i], LV_OBJ_FLAG_HIDDEN);
      tasks.ids[i] = 0;
      continue;
    }
    const pet::Task* task = list[i];
    tasks.ids[i] = task->id;
    lv_obj_remove_flag(tasks.buttons[i], LV_OBJ_FLAG_HIDDEN);
    bool is_done = task->done_day != -1;
    char due[16] = "";
    if (task->due_minute >= 0)
      std::snprintf(due, sizeof due, "%02d:%02d  ", (task->due_minute / 60) % 24, task->due_minute % 60);
    set_text(tasks.labels[i], "%s  %s%s", is_done ? LV_SYMBOL_OK : LV_SYMBOL_DUMMY "  ", due, task->title.c_str());
    lv_obj_set_style_text_color(tasks.labels[i], is_done ? col::dim() : col::text(), 0);
    lv_obj_set_style_bg_color(tasks.buttons[i], is_done ? lv_color_mix(col::tasks(), col::panel(), 60) : col::panel(),
                              0);
  }
}

// ================================================================== Progress

static struct {
  lv_obj_t *level, *xp_bar, *xp, *line, *quests[3], *boss_name, *boss_bar, *bond;
} prog;

static void prog_create(lv_obj_t* t) {
  prog.level = label(t, &lv_font_montserrat_28, col::gold(), "");
  lv_obj_align(prog.level, LV_ALIGN_TOP_MID, 0, 40);
  prog.xp_bar = bar(t, 240, 12, col::gold());
  lv_obj_align(prog.xp_bar, LV_ALIGN_TOP_MID, 0, 82);
  prog.xp = label(t, &lv_font_montserrat_14, col::dim(), "");
  lv_obj_align(prog.xp, LV_ALIGN_TOP_MID, 0, 98);
  prog.line = label(t, &lv_font_montserrat_16, col::text(), "");
  lv_obj_align(prog.line, LV_ALIGN_TOP_MID, 0, 124);

  lv_obj_t* qh = label(t, &lv_font_montserrat_16, col::pink(), "Daily quests");
  lv_obj_align(qh, LV_ALIGN_TOP_MID, 0, 160);
  for (int i = 0; i < 3; i++) {
    prog.quests[i] = label(t, &lv_font_montserrat_16, col::text(), "");
    lv_obj_align(prog.quests[i], LV_ALIGN_TOP_MID, 0, 186 + i * 24);
  }

  lv_obj_t* disc = backdrop(t, 84);
  lv_obj_align(disc, LV_ALIGN_TOP_LEFT, 88, 266);
  lv_obj_t* boss = sprite(t, "boss_blob", 2);
  lv_obj_align(boss, LV_ALIGN_TOP_LEFT, 98, 276);
  prog.boss_name = label(t, &lv_font_montserrat_16, col::text(), "");
  lv_obj_set_style_text_align(prog.boss_name, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(prog.boss_name, LV_ALIGN_TOP_LEFT, 190, 266);
  prog.boss_bar = bar(t, 170, 12, col::alert());
  lv_obj_align(prog.boss_bar, LV_ALIGN_TOP_LEFT, 190, 334);

  prog.bond = label(t, &lv_font_montserrat_14, col::dim(), "");
  lv_obj_align(prog.bond, LV_ALIGN_TOP_MID, 0, 368);
}

static const char* const kLife[] = {"Kitten", "Young cat", "Adult", "Wise elder"};

static void prog_refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  set_text(prog.level, "Level %d", g.st.level);
  lv_bar_set_value(prog.xp_bar, 100 * g.st.xp / g.xp_for_next_level(), LV_ANIM_OFF);
  set_text(prog.xp, "%d / %d XP", g.st.xp, g.xp_for_next_level());
  set_text(prog.line, "%d coin%s  -  streak %d  -  %d freeze%s", g.st.coins, g.st.coins == 1 ? "" : "s", g.st.streaks.overall,
           g.st.streaks.freezes, g.st.streaks.freezes == 1 ? "" : "s");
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

// ================================================================== Alarm settings

static struct {
  lv_obj_t *time, *sw;
} alarm;

static void alarm_step(lv_event_t* e) {
  pet::Alarm& a = game().st.alarm;
  int m = (a.minute + ptr_int(e) + 24 * 60) % (24 * 60);
  game().set_alarm(a.enabled, m);
  after_action();
}

static void alarm_toggle(lv_event_t* e) {
  lv_obj_t* sw = lv_event_get_target_obj(e);
  game().set_alarm(lv_obj_has_state(sw, LV_STATE_CHECKED), game().st.alarm.minute);
  after_action();
}

static void alarm_create(lv_obj_t* t) {
  page_title(t, "Alarm");
  lv_obj_t* disc = backdrop(t, 84);
  lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 74);
  lv_obj_t* icon = sprite(t, "icon_alarm", 2);
  lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 84);
  alarm.time = label(t, &lv_font_montserrat_48, col::text(), "");
  lv_obj_align(alarm.time, LV_ALIGN_CENTER, 0, -45);
  const int steps[4] = {-60, 60, -5, 5};
  const char* names[4] = {"-1 h", "+1 h", "-5 m", "+5 m"};
  for (int i = 0; i < 4; i++) {
    lv_obj_t* b = button(t, names[i], col::accent(), 76, 44);
    lv_obj_align(b, LV_ALIGN_CENTER, -126 + i * 84, 20);
    lv_obj_add_event_cb(b, alarm_step, LV_EVENT_CLICKED, (void*)(intptr_t)steps[i]);
    lv_obj_add_event_cb(b, alarm_step, LV_EVENT_LONG_PRESSED_REPEAT, (void*)(intptr_t)steps[i]);
  }
  alarm.sw = lv_switch_create(t);
  lv_obj_align(alarm.sw, LV_ALIGN_CENTER, 50, 80);
  lv_obj_set_style_bg_color(alarm.sw, col::accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
  lv_obj_add_event_cb(alarm.sw, alarm_toggle, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_t* l = label(t, &lv_font_montserrat_16, col::text(), "Weekdays");
  lv_obj_align(l, LV_ALIGN_CENTER, -40, 80);
  lv_obj_t* hint = label(t, &lv_font_montserrat_14, col::dim(),
                         "Lay me face down to start a\n25 min focus expedition");
  lv_obj_align(hint, LV_ALIGN_CENTER, 0, 140);
}

static void alarm_refresh() {
  const pet::Alarm& a = game().st.alarm;
  set_text(alarm.time, "%02d:%02d", a.minute / 60, a.minute % 60);
  if (a.enabled != lv_obj_has_state(alarm.sw, LV_STATE_CHECKED)) {
    if (a.enabled) lv_obj_add_state(alarm.sw, LV_STATE_CHECKED);
    else lv_obj_remove_state(alarm.sw, LV_STATE_CHECKED);
  }
}

// ================================================================== Alarm ringing overlay

static struct {
  lv_obj_t *root, *time, *cat;
  int stroke = 0;
} ring_ui;

static void ring_cat(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) ring_ui.stroke = 0;
  if (code != LV_EVENT_PRESSING) return;
  lv_point_t v;
  lv_indev_get_vect(lv_indev_active(), &v);
  ring_ui.stroke += std::abs(v.x) + std::abs(v.y);
  if (ring_ui.stroke > 200) {
    game().alarm_dismiss(now());
    game().pet(now());
    toast("Good morning!");
    after_action();
  }
}

static void ring_snooze(lv_event_t*) {
  game().alarm_snooze(now());
  toast("Snoozing for 9 minutes");
  after_action();
}

void alarm_overlay_create() {
  ring_ui.root = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(ring_ui.root);
  lv_obj_set_size(ring_ui.root, kScreen, kScreen);
  lv_obj_set_style_bg_color(ring_ui.root, col::bg(), 0);
  lv_obj_set_style_bg_opa(ring_ui.root, LV_OPA_COVER, 0);
  lv_obj_add_flag(ring_ui.root, LV_OBJ_FLAG_CLICKABLE);  // swallow touches behind it
  lv_obj_remove_flag(ring_ui.root, LV_OBJ_FLAG_SCROLLABLE);

  ring_ui.time = label(ring_ui.root, &lv_font_montserrat_48, col::text(), "");
  lv_obj_align(ring_ui.time, LV_ALIGN_TOP_MID, 0, 44);
  lv_obj_t* disc = backdrop(ring_ui.root, 280);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, 30);
  ring_ui.cat = sprite(ring_ui.root, "cat_sleep_s0", kSpriteScale);
  lv_obj_align(ring_ui.cat, LV_ALIGN_CENTER, 0, 10);
  lv_obj_add_flag(ring_ui.cat, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(ring_ui.cat, LV_OBJ_FLAG_SCROLL_CHAIN);  // keep the stroke on the cat
  lv_obj_add_event_cb(ring_ui.cat, ring_cat, LV_EVENT_ALL, nullptr);
  lv_obj_t* icon = sprite(ring_ui.root, "icon_alarm", 2);
  lv_obj_align(icon, LV_ALIGN_CENTER, 110, -90);
  lv_obj_t* hint = label(ring_ui.root, &lv_font_montserrat_16, col::pink(), "Stroke the cat to wake up");
  lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 104);
  lv_obj_t* snooze = button(ring_ui.root, "Snooze", col::accent(), 140, 46);
  lv_obj_align(snooze, LV_ALIGN_BOTTOM_MID, 0, -40);
  lv_obj_add_event_cb(snooze, ring_snooze, LV_EVENT_CLICKED, nullptr);
  lv_obj_add_flag(ring_ui.root, LV_OBJ_FLAG_HIDDEN);
}

void alarm_overlay_refresh() {
  const pet::Game& g = game();
  if (!g.st.alarm.ringing) {
    lv_obj_add_flag(ring_ui.root, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(ring_ui.root, LV_OBJ_FLAG_HIDDEN);
  int m = pet::minute_of_day(now());
  set_text(ring_ui.time, "%02d:%02d", m / 60, m % 60);
  char name[32];
  std::snprintf(name, sizeof name, "cat_sleep_s%d", g.st.shown_stage);
  set_sprite(ring_ui.cat, name);
}

// ================================================================== registry

void pages_create(lv_obj_t* tv) {
  water_create(add_tile(tv, 1, false));
  vit_create(add_tile(tv, 2, false));
  act_create(add_tile(tv, 3, false));
  wt_create(add_tile(tv, 4, false));
  tasks_create(add_tile(tv, 5, false));
  prog_create(add_tile(tv, 6, false));
  alarm_create(add_tile(tv, 7, true));
}

void pages_refresh() {
  // Only the visible page (and its neighbours, for swipe previews) needs fresh data.
  int p = current_page();
  auto near = [p](int i) { return i >= p - 1 && i <= p + 1; };
  if (near(1)) water_refresh();
  if (near(2)) vit_refresh();
  if (near(3)) act_refresh();
  if (near(4)) wt_refresh();
  if (near(5)) tasks_refresh();
  if (near(6)) prog_refresh();
  if (near(7)) alarm_refresh();
}

}  // namespace ui
