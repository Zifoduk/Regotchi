// The swipe pages around Home, plus the alarm-ringing overlay.
//   Left of Home (doing things):  Weigh-in (Weight plan below it) | Activity timer | Tasks
//   Right of Home (settings):     Alarm | Settings
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/balance.hpp"
#include "ui/ui.hpp"

namespace ui {

namespace B = pet::balance;

static int ptr_int(lv_event_t* e) { return (int)(intptr_t)lv_event_get_user_data(e); }
static void* int_ptr(int v) { return (void*)(intptr_t)v; }

static lv_obj_t* add_tile(lv_obj_t* tv, int col, int row, lv_dir_t dir) {
  lv_obj_t* t = lv_tileview_add_tile(tv, (uint8_t)col, (uint8_t)row, dir);
  lv_obj_remove_flag(t, LV_OBJ_FLAG_SCROLLABLE);
  return t;
}

// "3 Mar" for a game day.
static const char* date_text(int day) {
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  static char bufs[4][16];
  static int next = 0;
  char* b = bufs[next++ % 4];
  int y, m, d;
  pet::date_of(pet::day_start(day), y, m, d);
  std::snprintf(b, 16, "%d %s", d, kMonths[(m - 1) % 12]);
  return b;
}

static void stepper_events(lv_obj_t* b, lv_event_cb_t cb, int step) {
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, int_ptr(step));
  lv_obj_add_event_cb(b, cb, LV_EVENT_LONG_PRESSED_REPEAT, int_ptr(step));
}

// ================================================================== Weigh-in (col 0, row 0)

static struct {
  lv_obj_t *value, *banner, *info;
  float edit = 0;
  bool touched = false;
} wt;

static void wt_step(lv_event_t* e) {
  if (wt.edit <= 0) wt.edit = 70.f;
  wt.edit = std::round((wt.edit + ptr_int(e) * 0.1f) * 10.f) / 10.f;
  wt.touched = true;
  refresh();
}

static void wt_save(lv_event_t*) {
  if (wt.edit <= 0) return;
  game().log_weight(wt.edit, now());
  wt.touched = false;
  toast("Weight logged");
  after_action();
  go_home();
}

static void wt_create(lv_obj_t* t) {
  page_title(t, "Weigh-in");
  wt.value = label(t, &lv_font_montserrat_48, col::text());
  lv_obj_align(wt.value, LV_ALIGN_CENTER, 0, -95);
  lv_obj_t* unit = label(t, &lv_font_montserrat_16, col::dim(), "kg");
  lv_obj_align(unit, LV_ALIGN_CENTER, 0, -55);
  for (int s = -1; s <= 1; s += 2) {
    lv_obj_t* b = button(t, s < 0 ? LV_SYMBOL_MINUS : LV_SYMBOL_PLUS, col::accent(), 64, 64);
    lv_obj_align(b, LV_ALIGN_CENTER, s * 135, -90);
    stepper_events(b, wt_step, s);
  }
  lv_obj_t* save = button(t, "Log weight", col::accent(), 180, 52);
  button_fill(save, col::accent(), col::ink());
  lv_obj_align(save, LV_ALIGN_CENTER, 0, -2);
  lv_obj_add_event_cb(save, wt_save, LV_EVENT_CLICKED, nullptr);
  wt.banner = label(t, &lv_font_montserrat_16, col::alert());
  lv_obj_align(wt.banner, LV_ALIGN_CENTER, 0, 50);
  wt.info = label(t, &lv_font_montserrat_16, col::dim());
  lv_obj_align(wt.info, LV_ALIGN_CENTER, 0, 100);
  lv_obj_t* hint = label(t, &lv_font_montserrat_14, col::pink(), LV_SYMBOL_UP "  Swipe up for your plan");
  lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -50);
}

static void wt_refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  pet::WeightInfo w = g.weight(t);
  if (!wt.touched) wt.edit = w.has_data ? w.latest : 70.f;
  set_text(wt.value, "%.1f", wt.edit);
  if (!w.has_data) {
    set_text(wt.banner, "First weigh-in needed");
    set_text(wt.info, "Your cat's body follows your\n7-day average weight.");
    return;
  }
  if (w.weigh_in_due) {
    lv_obj_set_style_text_color(wt.banner, col::alert(), 0);
    set_text(wt.banner, "Weigh-in due! (%d days)", w.days_since);
  } else {
    lv_obj_set_style_text_color(wt.banner, col::vitamins(), 0);
    if (g.day(pet::day_of(t)).weighed) set_text(wt.banner, LV_SYMBOL_OK " Logged today");
    else set_text(wt.banner, "Next weigh-in in %d days", B::kWeighInIntervalDays - w.days_since);
  }
  set_text(wt.info, "7-day avg %.1f kg  -  lost %.1f kg\nGoal %.1f kg  -  body stage %d / %d", w.avg7, w.lost,
           w.goal, w.shown_stage + 1, B::kBodyStages);
}

// ================================================================== Weight plan (col 0, row 1)

constexpr int kChartPoints = 42;  // six weeks on screen

static struct {
  lv_obj_t *pace, *status, *chart, *week, *adherence, *empty, *body;
  lv_chart_series_t *line, *avg;
} plan_ui;

static lv_obj_t* g_settings_plan_row = nullptr;  // "Change plan" scrolls Settings here
static lv_obj_t* g_settings_list = nullptr;

static void plan_change(lv_event_t*) {
  go_page(kPageSettings);
  if (!g_settings_plan_row) return;
  lv_obj_update_layout(g_settings_list);
  lv_obj_scroll_to_y(g_settings_list, lv_obj_get_y(g_settings_plan_row) - 70, LV_ANIM_OFF);
}

static void plan_create(lv_obj_t* t) {
  page_title(t, "Weight plan");
  plan_ui.empty = label(t, &lv_font_montserrat_16, col::dim(),
                        "Your plan starts with\nyour first weigh-in.\n\n" LV_SYMBOL_DOWN "  Swipe down to weigh in");
  lv_obj_center(plan_ui.empty);

  lv_obj_t* body = lv_obj_create(t);
  lv_obj_remove_style_all(body);
  lv_obj_set_size(body, kScreen, kScreen);
  lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(body, LV_OBJ_FLAG_CLICKABLE);
  plan_ui.body = body;

  plan_ui.pace = label(body, &lv_font_montserrat_16, col::text());
  lv_obj_align(plan_ui.pace, LV_ALIGN_TOP_MID, 0, 76);
  plan_ui.status = label(body, &lv_font_montserrat_20, col::vitamins());
  lv_obj_align(plan_ui.status, LV_ALIGN_TOP_MID, 0, 100);

  lv_obj_t* c = lv_chart_create(body);
  plan_ui.chart = c;
  lv_obj_set_size(c, 330, 130);
  lv_obj_align(c, LV_ALIGN_TOP_MID, 0, 134);
  lv_chart_set_type(c, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(c, kChartPoints);
  lv_chart_set_div_line_count(c, 3, 0);
  lv_obj_set_style_bg_color(c, col::panel(), 0);
  lv_obj_set_style_border_width(c, 0, 0);
  lv_obj_set_style_radius(c, 12, 0);
  lv_obj_set_style_pad_all(c, 10, 0);
  lv_obj_set_style_line_color(c, lv_color_hex(0x33303A), LV_PART_MAIN);
  lv_obj_set_style_line_width(c, 3, LV_PART_ITEMS);
  lv_obj_set_style_width(c, 0, LV_PART_INDICATOR);  // no point markers
  lv_obj_set_style_height(c, 0, LV_PART_INDICATOR);
  lv_obj_remove_flag(c, LV_OBJ_FLAG_CLICKABLE);
  plan_ui.line = lv_chart_add_series(c, col::dim(), LV_CHART_AXIS_PRIMARY_Y);
  plan_ui.avg = lv_chart_add_series(c, col::accent(), LV_CHART_AXIS_PRIMARY_Y);

  lv_obj_t* legend = label(body, &lv_font_montserrat_14, col::dim(), "");
  lv_label_set_recolor(legend, true);
  lv_label_set_text(legend, "#8C8494 - plan#    #F38AAD - your 7-day average#");
  lv_obj_align(legend, LV_ALIGN_TOP_MID, 0, 268);

  plan_ui.week = label(body, &lv_font_montserrat_16, col::text());
  lv_obj_align(plan_ui.week, LV_ALIGN_TOP_MID, 0, 292);
  plan_ui.adherence = label(body, &lv_font_montserrat_16, col::gold());
  lv_obj_align(plan_ui.adherence, LV_ALIGN_TOP_MID, 0, 316);
  lv_obj_t* change = button(body, "Change plan", col::accent(), 170, 42);
  lv_obj_align(change, LV_ALIGN_TOP_MID, 0, 348);
  lv_obj_add_event_cb(change, plan_change, LV_EVENT_CLICKED, nullptr);
}

static void plan_refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  pet::PlanInfo p = g.plan(t);
  show(plan_ui.empty, !p.active);
  show(plan_ui.body, p.active);
  if (!p.active) return;

  const char* by = p.goal_day >= 0 ? date_text(p.goal_day) : "-";
  set_text(plan_ui.pace, "%.1f kg/week  -  goal %.1f kg by %s%s", p.pace, g.st.goal_kg, by,
           p.capped ? "\n(date moved: pace capped for safety)" : "");
  if (p.status > 0) {
    lv_obj_set_style_text_color(plan_ui.status, col::vitamins(), 0);
    set_text(plan_ui.status, "Ahead by %.1f kg", -p.diff);
  } else if (p.status < 0) {
    lv_obj_set_style_text_color(plan_ui.status, col::alert(), 0);
    set_text(plan_ui.status, "Behind by %.1f kg", p.diff);
  } else {
    lv_obj_set_style_text_color(plan_ui.status, col::vitamins(), 0);
    set_text(plan_ui.status, "On track");
  }

  // Chart: the plan line and the 7-day average, from the plan start (or the last six weeks).
  int today = pet::day_of(t);
  int first = std::max(g.st.plan.start_day, today + 7 - (kChartPoints - 1));
  float lo = 1e9f, hi = -1e9f;
  float line[kChartPoints], avg[kChartPoints];
  bool has[kChartPoints];
  for (int i = 0; i < kChartPoints; i++) {
    int d = first + i;
    line[i] = g.plan_kg_at(d);
    has[i] = false;
    if (d <= today) avg[i] = g.avg7_at(d, &has[i]);
    lo = std::min(lo, line[i]);
    hi = std::max(hi, line[i]);
    if (has[i]) {
      lo = std::min(lo, avg[i]);
      hi = std::max(hi, avg[i]);
    }
  }
  int ymin = (int)std::floor(lo * 10.f) - 5, ymax = (int)std::ceil(hi * 10.f) + 5;
  lv_chart_set_axis_range(plan_ui.chart, LV_CHART_AXIS_PRIMARY_Y, ymin, ymax);
  int32_t* ly = lv_chart_get_series_y_array(plan_ui.chart, plan_ui.line);
  int32_t* ay = lv_chart_get_series_y_array(plan_ui.chart, plan_ui.avg);
  for (int i = 0; i < kChartPoints; i++) {
    ly[i] = (int32_t)std::lround(line[i] * 10.f);
    ay[i] = has[i] ? (int32_t)std::lround(avg[i] * 10.f) : LV_CHART_POINT_NONE;
  }
  lv_chart_refresh(plan_ui.chart);

  set_text(plan_ui.week, "This week: reach %.1f kg by %s", p.week_target, date_text(p.week_end_day));
  if (p.weeks_total == 0) set_text(plan_ui.adherence, "First plan week in progress");
  else set_text(plan_ui.adherence, "Weeks on target: %d of %d", p.weeks_met, p.weeks_total);
}

// ================================================================== Activity timer (col 1)

static struct {
  lv_obj_t *ring, *idle, *live;
  lv_obj_t *today, *chips[4], *start;
  lv_obj_t *type, *elapsed, *live_today, *cat, *pause, *finish, *discard;
  int selected = -1;
} act;

static void act_chip(lv_event_t* e) {
  act.selected = ptr_int(e);
  sound("tap");
  refresh();
}

static void act_start(lv_event_t*) {
  int type = act.selected >= 0 ? act.selected : game().st.last_activity_type;
  game().activity_start(type, now());
  act.selected = -1;
  after_action();
}

static void act_pause(lv_event_t*) {
  pet::Game& g = game();
  if (g.activity_running()) g.activity_pause(now());
  else g.activity_resume(now());
  after_action();
}

static void act_finish(lv_event_t*) {
  game().activity_finish(now());
  after_action();
  go_home();
}

static void act_discard(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_SHORT_CLICKED) {
    toast("Hold to discard this activity");
    return;
  }
  game().activity_discard(now());
  after_action();
}

static void act_create(lv_obj_t* t) {
  act.ring = page_ring(t, col::activity());
  page_title(t, "Activity");

  // Idle: pick a type, then start the timer.
  act.idle = lv_obj_create(t);
  lv_obj_remove_style_all(act.idle);
  lv_obj_set_size(act.idle, kScreen, kScreen);
  lv_obj_remove_flag(act.idle, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(act.idle, LV_OBJ_FLAG_CLICKABLE);
  act.today = label(act.idle, &lv_font_montserrat_16, col::dim());
  lv_obj_align(act.today, LV_ALIGN_TOP_MID, 0, 80);
  for (int i = 0; i < 4 && i < pet::kActivityTypeCount; i++) {
    act.chips[i] = button(act.idle, pet::kActivityTypes[i], col::activity(), 136, 50);
    lv_obj_align(act.chips[i], LV_ALIGN_CENTER, (i % 2) ? 72 : -72, -58 + (i / 2) * 60);
    lv_obj_add_event_cb(act.chips[i], act_chip, LV_EVENT_CLICKED, int_ptr(i));
  }
  act.start = button(act.idle, LV_SYMBOL_PLAY "\nStart", col::activity(), 112, 112);
  lv_obj_set_style_radius(act.start, LV_RADIUS_CIRCLE, 0);
  button_fill(act.start, col::activity(), col::ink());
  lv_obj_align(act.start, LV_ALIGN_CENTER, 0, 100);
  lv_obj_add_event_cb(act.start, act_start, LV_EVENT_CLICKED, nullptr);

  // Running / paused: the live timer.
  act.live = lv_obj_create(t);
  lv_obj_remove_style_all(act.live);
  lv_obj_set_size(act.live, kScreen, kScreen);
  lv_obj_remove_flag(act.live, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(act.live, LV_OBJ_FLAG_CLICKABLE);
  act.type = label(act.live, &lv_font_montserrat_16, col::activity());
  lv_obj_align(act.type, LV_ALIGN_TOP_MID, 0, 78);
  act.elapsed = label(act.live, &lv_font_montserrat_48, col::text());
  lv_obj_align(act.elapsed, LV_ALIGN_TOP_MID, 0, 100);
  act.live_today = label(act.live, &lv_font_montserrat_14, col::dim());
  lv_obj_align(act.live_today, LV_ALIGN_TOP_MID, 0, 156);
  lv_obj_t* disc = backdrop(act.live, 112);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, 10);
  act.cat = sprite(act.live, "cat_active_s0", 1);
  lv_obj_align(act.cat, LV_ALIGN_CENTER, 0, 4);
  act.pause = button(act.live, "", col::activity(), 128, 54);
  lv_obj_align(act.pause, LV_ALIGN_CENTER, -70, 104);
  lv_obj_add_event_cb(act.pause, act_pause, LV_EVENT_CLICKED, nullptr);
  act.finish = button(act.live, LV_SYMBOL_OK " Finish", col::vitamins(), 128, 54);
  button_fill(act.finish, col::vitamins(), col::ink());
  lv_obj_align(act.finish, LV_ALIGN_CENTER, 70, 104);
  lv_obj_add_event_cb(act.finish, act_finish, LV_EVENT_CLICKED, nullptr);
  act.discard = button(act.live, LV_SYMBOL_TRASH " Hold to discard", col::alert(), 200, 36);
  lv_obj_set_style_border_width(act.discard, 1, 0);
  lv_obj_set_style_text_font(lv_obj_get_child(act.discard, 0), &lv_font_montserrat_14, 0);
  lv_obj_align(act.discard, LV_ALIGN_CENTER, 0, 158);
  lv_obj_add_event_cb(act.discard, act_discard, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(act.discard, act_discard, LV_EVENT_LONG_PRESSED, nullptr);
}

static void act_refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  int today = g.active_minutes_today(t);
  int pct = 100 * today / std::max(1, g.st.activity_goal);
  lv_arc_set_value(act.ring, std::min(100, pct));
  const pet::ActivitySession& s = g.st.activity;
  show(act.idle, !s.active);
  show(act.live, s.active);

  if (!s.active) {
    set_text(act.today, "Today %d / %d min  -  streak %d", today, g.st.activity_goal, g.st.streaks.activity);
    int sel = act.selected >= 0 ? act.selected : g.st.last_activity_type;
    for (int i = 0; i < 4 && i < pet::kActivityTypeCount; i++) {
      bool on = i == sel;
      button_fill(act.chips[i], on ? col::activity() : col::panel(), on ? col::ink() : col::text());
    }
    return;
  }

  bool running = s.paused_at == 0;
  int secs = g.activity_elapsed(t);
  if (running) set_text(act.type, "%s", pet::kActivityTypes[s.type]);
  else set_text(act.type, "%s  -  PAUSED", pet::kActivityTypes[s.type]);
  lv_obj_set_style_text_color(act.type, running ? col::activity() : col::gold(), 0);
  if (secs >= 3600) set_text(act.elapsed, "%d:%02d:%02d", secs / 3600, secs / 60 % 60, secs % 60);
  else set_text(act.elapsed, "%02d:%02d", secs / 60, secs % 60);
  lv_obj_set_style_text_color(act.elapsed, running ? col::text() : col::dim(), 0);
  set_text(act.live_today, "Today %d / %d min", today, g.st.activity_goal);
  char name[32];
  std::snprintf(name, sizeof name, running ? "cat_active_s%d" : "cat_idle_s%d", g.st.shown_stage);
  set_sprite(act.cat, name);
  set_text(lv_obj_get_child(act.pause, 0), running ? LV_SYMBOL_PAUSE " Pause" : LV_SYMBOL_PLAY " Resume");
  button_fill(act.pause, running ? col::panel() : col::activity(), running ? col::text() : col::ink());
  show(act.discard, !running);
}

// ================================================================== Tasks (col 2)

static struct {
  lv_obj_t* buttons[B::kMaxTasksShown];
  lv_obj_t* labels[B::kMaxTasksShown];
  int ids[B::kMaxTasksShown];
  lv_obj_t *summary, *empty;
} tasks;

static void task_tap(lv_event_t* e) {
  int id = tasks.ids[ptr_int(e)];
  if (id <= 0) return;
  pet::Game& g = game();
  for (const pet::Task& t : g.st.tasks) {
    if (t.id != id) continue;
    if (t.done_day != -1) {
      g.undo_task(id, now());
    } else {
      g.complete_task(id, now());
      std::string text = "Done: " + t.title;
      toast_undo(text.c_str(), [id] { game().undo_task(id, now()); });
    }
    break;
  }
  after_action();
}

static void task_new(lv_event_t*) { newtask_open(); }

static void tasks_create(lv_obj_t* t) {
  page_title(t, "Tasks");
  tasks.summary = label(t, &lv_font_montserrat_16, col::dim());
  lv_obj_align(tasks.summary, LV_ALIGN_TOP_MID, 0, 76);
  for (int i = 0; i < B::kMaxTasksShown; i++) {
    tasks.buttons[i] = button(t, "", col::tasks(), 330, 46);
    lv_obj_set_style_radius(tasks.buttons[i], 14, 0);
    lv_obj_align(tasks.buttons[i], LV_ALIGN_TOP_MID, 0, 104 + i * 54);
    tasks.labels[i] = lv_obj_get_child(tasks.buttons[i], 0);
    lv_label_set_long_mode(tasks.labels[i], LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(tasks.labels[i], 300);
    lv_obj_set_style_text_align(tasks.labels[i], LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_add_event_cb(tasks.buttons[i], task_tap, LV_EVENT_CLICKED, int_ptr(i));
  }
  tasks.empty = label(t, &lv_font_montserrat_16, col::dim(), "No tasks for today.\nTap  + New task  and say it.");
  lv_obj_align(tasks.empty, LV_ALIGN_CENTER, 0, -40);
  lv_obj_t* add = button(t, LV_SYMBOL_PLUS " New task", col::tasks(), 200, 48);
  button_fill(add, col::tasks(), col::ink());
  lv_obj_align(add, LV_ALIGN_TOP_MID, 0, 326);
  lv_obj_add_event_cb(add, task_new, LV_EVENT_CLICKED, nullptr);
}

static void tasks_refresh() {
  pet::Time t = now();
  int d = pet::day_of(t);
  auto list = game().tasks_today(t);
  int done = 0;
  for (auto* task : list) done += task->done_day == d;
  set_text(tasks.summary, "%d of %d done  -  streak %d", done, (int)list.size(), game().st.streaks.tasks);
  show(tasks.empty, list.empty());
  for (int i = 0; i < B::kMaxTasksShown; i++) {
    if (i >= (int)list.size()) {
      show(tasks.buttons[i], false);
      tasks.ids[i] = 0;
      continue;
    }
    const pet::Task* task = list[i];
    tasks.ids[i] = task->id;
    show(tasks.buttons[i], true);
    bool is_done = task->done_day != -1;
    char due[16] = "";
    if (task->due_minute >= 0) std::snprintf(due, sizeof due, "%s  ", clock_text(task->due_minute));
    set_text(tasks.labels[i], "%s  %s%s", is_done ? LV_SYMBOL_OK : "  ", due, task->title.c_str());
    lv_obj_set_style_text_color(tasks.labels[i], is_done ? col::dim() : col::text(), 0);
    lv_obj_set_style_bg_color(tasks.buttons[i], is_done ? lv_color_mix(col::tasks(), col::panel(), 60) : col::panel(),
                              0);
  }
}

// ================================================================== Alarm (col 4)

static struct {
  lv_obj_t *time, *sw, *repeat;
} alarm;

struct Repeat { uint8_t mask; const char* name; };
static const Repeat kRepeats[] = {{0x7F, "Every day"}, {0x1F, "Weekdays"}, {0x60, "Weekends"}};

static void alarm_step(lv_event_t* e) {
  const pet::Alarm& a = game().st.alarm;
  game().set_alarm(a.enabled, (a.minute + ptr_int(e) + 24 * 60) % (24 * 60));
  after_action();
}

static void alarm_toggle(lv_event_t* e) {
  lv_obj_t* sw = lv_event_get_target_obj(e);
  game().set_alarm(lv_obj_has_state(sw, LV_STATE_CHECKED), game().st.alarm.minute);
  after_action();
}

static void alarm_repeat(lv_event_t*) {
  uint8_t mask = game().st.alarm.days_mask;
  int n = (int)(sizeof kRepeats / sizeof kRepeats[0]);
  int next = 0;
  for (int i = 0; i < n; i++)
    if (kRepeats[i].mask == mask) next = (i + 1) % n;
  game().set_alarm_days(kRepeats[next].mask);
  after_action();
}

static void alarm_create(lv_obj_t* t) {
  page_title(t, "Alarm");
  lv_obj_t* disc = backdrop(t, 84);
  lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 74);
  lv_obj_t* icon = sprite(t, "icon_alarm", 2);
  lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 84);
  alarm.time = label(t, &lv_font_montserrat_48, col::text());
  lv_obj_align(alarm.time, LV_ALIGN_CENTER, 0, -40);
  const int steps[4] = {-60, 60, -5, 5};
  const char* names[4] = {"-1 h", "+1 h", "-5 m", "+5 m"};
  for (int i = 0; i < 4; i++) {
    lv_obj_t* b = button(t, names[i], col::accent(), 76, 44);
    lv_obj_align(b, LV_ALIGN_CENTER, -126 + i * 84, 22);
    stepper_events(b, alarm_step, steps[i]);
  }
  lv_obj_t* l = label(t, &lv_font_montserrat_16, col::text(), "Alarm on");
  lv_obj_align(l, LV_ALIGN_CENTER, -40, 80);
  alarm.sw = lv_switch_create(t);
  lv_obj_align(alarm.sw, LV_ALIGN_CENTER, 50, 80);
  lv_obj_set_style_bg_color(alarm.sw, col::accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
  lv_obj_add_event_cb(alarm.sw, alarm_toggle, LV_EVENT_VALUE_CHANGED, nullptr);
  alarm.repeat = button(t, "", col::accent(), 230, 44);
  lv_obj_align(alarm.repeat, LV_ALIGN_CENTER, 0, 136);
  lv_obj_add_event_cb(alarm.repeat, alarm_repeat, LV_EVENT_CLICKED, nullptr);
}

static void alarm_refresh() {
  const pet::Alarm& a = game().st.alarm;
  set_text(alarm.time, "%s", clock_text(a.minute));
  if (a.enabled != lv_obj_has_state(alarm.sw, LV_STATE_CHECKED)) {
    if (a.enabled) lv_obj_add_state(alarm.sw, LV_STATE_CHECKED);
    else lv_obj_remove_state(alarm.sw, LV_STATE_CHECKED);
  }
  const char* name = "Custom days";
  for (const Repeat& r : kRepeats)
    if (r.mask == a.days_mask) name = r.name;
  set_text(lv_obj_get_child(alarm.repeat, 0), LV_SYMBOL_LOOP "  Repeat: %s", name);
}

// ================================================================== Settings (col 5)

// One row: name on the left, then [-] value [+] (or a single control) on the right.
struct SettingRow {
  lv_obj_t *row, *value;
};

static SettingRow setting_row(lv_obj_t* list, const char* name, lv_event_cb_t step_cb, int step) {
  SettingRow r;
  r.row = lv_obj_create(list);
  lv_obj_remove_style_all(r.row);
  lv_obj_set_size(r.row, 330, 52);
  lv_obj_set_style_bg_color(r.row, col::panel(), 0);
  lv_obj_set_style_bg_opa(r.row, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(r.row, 14, 0);
  lv_obj_set_style_pad_hor(r.row, 12, 0);
  lv_obj_remove_flag(r.row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(r.row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* n = label(r.row, &lv_font_montserrat_16, col::text(), name);
  lv_obj_align(n, LV_ALIGN_LEFT_MID, 0, 0);
  r.value = label(r.row, &lv_font_montserrat_16, col::pink());
  if (step_cb) {
    lv_obj_t* minus = button(r.row, LV_SYMBOL_MINUS, col::accent(), 40, 36);
    lv_obj_align(minus, LV_ALIGN_RIGHT_MID, -136, 0);
    stepper_events(minus, step_cb, -step);
    lv_obj_t* plus = button(r.row, LV_SYMBOL_PLUS, col::accent(), 40, 36);
    lv_obj_align(plus, LV_ALIGN_RIGHT_MID, 0, 0);
    stepper_events(plus, step_cb, step);
    lv_obj_set_width(r.value, 92);
    lv_obj_align(r.value, LV_ALIGN_RIGHT_MID, -42, 0);
  } else {
    lv_obj_align(r.value, LV_ALIGN_RIGHT_MID, 0, 0);
  }
  return r;
}

static struct {
  SettingRow water, activity, vitamin, goal, mode, pace, date, brightness, focus, sound;
  lv_obj_t *plan_note, *sound_sw, *mode_btn;
} set_ui;

static void set_water(lv_event_t* e) {
  game().set_water_goal(game().st.water_goal + ptr_int(e));
  after_action();
}
static void set_activity(lv_event_t* e) {
  game().set_activity_goal(game().st.activity_goal + ptr_int(e));
  after_action();
}
static void set_vitamin(lv_event_t* e) {
  pet::Game& g = game();
  if (g.st.vitamins.empty()) return;
  int m = g.st.vitamins[0].minute + ptr_int(e);
  g.set_vitamin_minute(0, (m + 1440) % 1440);
  after_action();
}
static void set_goal(lv_event_t* e) {
  pet::Game& g = game();
  if (g.st.weights.empty()) {
    toast("Your goal is set from your first weigh-in");
    return;
  }
  float goal = g.st.goal_kg;
  g.set_weight_goal(goal + ptr_int(e) * 0.5f, now());
  after_action();
}
static void set_mode(lv_event_t*) {
  pet::Game& g = game();
  g.set_plan_mode(g.st.plan.mode == pet::PlanMode::Pace ? pet::PlanMode::TargetDate : pet::PlanMode::Pace, now());
  after_action();
}
static void set_pace(lv_event_t* e) {
  pet::Game& g = game();
  float pace = g.st.plan.pace > 0 ? g.st.plan.pace : B::kDefaultPaceKgWeek;
  g.set_plan_pace(pace + ptr_int(e) * 0.1f, now());
  after_action();
}
static void set_date(lv_event_t* e) {
  pet::Game& g = game();
  int d = g.st.plan.target_day >= 0 ? g.st.plan.target_day : pet::day_of(now()) + 12 * 7;
  g.set_plan_target_day(d + ptr_int(e), now());
  after_action();
}
static void set_brightness(lv_event_t* e) {
  game().set_brightness(game().st.settings.brightness + ptr_int(e));
  after_action();
}
static void set_focus(lv_event_t* e) {
  game().set_focus_minutes(game().st.settings.focus_minutes + ptr_int(e));
  after_action();
}
static void set_sound(lv_event_t* e) {
  game().set_sound(lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED));
  after_action();
}
// Measured a moment after the tap, so the jolt of the finger has died away.
static constexpr uint32_t kCalibrateDelayMs = 2000;
static bool s_calibrating = false;

static void calibrate_done(lv_timer_t*) {
  s_calibrating = false;
  switch (hw().calibrate_motion()) {
    case hal::Calibration::Ok:
      game().focus_cancel();  // lying screen up: any trip running now was a misreading
      pump();
      toast("Motion sensor calibrated");
      hw().tone(1320, 80);
      break;
    case hal::Calibration::NotStill: toast("I moved - lay me flat and try again"); break;
    case hal::Calibration::NoSensor: toast("No motion sensor found"); break;
  }
}

static void set_calibrate(lv_event_t*) {
  if (s_calibrating) return;
  s_calibrating = true;
  toast("Lay me flat, screen up, and keep still...");
  lv_timer_t* t = lv_timer_create(calibrate_done, kCalibrateDelayMs, nullptr);
  lv_timer_set_repeat_count(t, 1);
}

static void set_reset(lv_event_t* e) {
  if (lv_event_get_code(e) == LV_EVENT_SHORT_CLICKED) {
    toast("Hold to start over with a new kitten");
    return;
  }
  game().new_game(now());
  game().dirty = true;
  toast("A new kitten has arrived");
  after_action();
  go_home();
}

static void settings_create(lv_obj_t* t) {
  lv_obj_t* list = lv_obj_create(t);
  g_settings_list = list;
  lv_obj_remove_style_all(list);
  lv_obj_set_size(list, kScreen, kScreen);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_top(list, 44, 0);
  lv_obj_set_style_pad_bottom(list, 90, 0);
  lv_obj_set_style_pad_row(list, 8, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

  lv_obj_t* title = label(list, &lv_font_montserrat_20, col::pink(), "Settings");
  lv_obj_set_style_pad_bottom(title, 10, 0);

  auto heading = [list](const char* text) {
    lv_obj_t* h = label(list, &lv_font_montserrat_14, col::dim(), text);
    lv_obj_set_style_pad_top(h, 6, 0);
    return h;
  };

  heading("Daily goals");
  set_ui.water = setting_row(list, "Water", set_water, 1);
  set_ui.activity = setting_row(list, "Activity", set_activity, B::kActivityGoalStep);
  set_ui.vitamin = setting_row(list, "Vitamins at", set_vitamin, B::kVitaminStepMin);

  g_settings_plan_row = heading("Weight plan");
  set_ui.goal = setting_row(list, "Goal", set_goal, 1);
  set_ui.mode = setting_row(list, "Plan by", nullptr, 0);
  set_ui.mode_btn = button(set_ui.mode.row, "", col::accent(), 150, 36);
  lv_obj_align(set_ui.mode_btn, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_add_event_cb(set_ui.mode_btn, set_mode, LV_EVENT_CLICKED, nullptr);
  set_ui.pace = setting_row(list, "Pace", set_pace, 1);
  set_ui.date = setting_row(list, "Reach goal", set_date, 7);
  set_ui.plan_note = label(list, &lv_font_montserrat_14, col::dim());

  heading("Device");
  set_ui.sound = setting_row(list, "Sound", nullptr, 0);
  set_ui.sound_sw = lv_switch_create(set_ui.sound.row);
  lv_obj_align(set_ui.sound_sw, LV_ALIGN_RIGHT_MID, 0, 0);
  lv_obj_set_style_bg_color(set_ui.sound_sw, col::accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
  lv_obj_add_event_cb(set_ui.sound_sw, set_sound, LV_EVENT_VALUE_CHANGED, nullptr);
  set_ui.brightness = setting_row(list, "Brightness", set_brightness, 1);
  set_ui.focus = setting_row(list, "Focus trip", set_focus, B::kFocusStep);
  lv_obj_t* focus_hint = label(list, &lv_font_montserrat_14, col::dim(), "Lay me face down to start a focus trip");
  (void)focus_hint;
  lv_obj_t* calibrate = button(list, "Calibrate motion", col::accent(), 220, 44);
  lv_obj_add_event_cb(calibrate, set_calibrate, LV_EVENT_CLICKED, nullptr);
  label(list, &lv_font_montserrat_14, col::dim(), "Lay me flat, screen up, then tap");

  lv_obj_t* reset = button(list, "Hold to reset game", col::alert(), 220, 44);
  lv_obj_set_style_margin_top(reset, 14, 0);
  lv_obj_add_event_cb(reset, set_reset, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(reset, set_reset, LV_EVENT_LONG_PRESSED, nullptr);
}

static void settings_refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  const pet::State& s = g.st;
  set_text(set_ui.water.value, "%d glasses", s.water_goal);
  set_text(set_ui.activity.value, "%d min", s.activity_goal);
  set_text(set_ui.vitamin.value, "%s", s.vitamins.empty() ? "-" : clock_text(s.vitamins[0].minute));
  if (s.weights.empty()) set_text(set_ui.goal.value, "After 1st\nweigh-in");
  else set_text(set_ui.goal.value, "%.1f kg", s.goal_kg);

  bool pace_mode = s.plan.mode == pet::PlanMode::Pace;
  set_text(lv_obj_get_child(set_ui.mode_btn, 0), pace_mode ? "Weekly pace" : "Target date");
  show(set_ui.pace.row, pace_mode);
  show(set_ui.date.row, !pace_mode);
  pet::PlanInfo p = g.plan(t);
  set_text(set_ui.pace.value, "%.1f kg/wk", s.plan.pace);
  int target = s.plan.target_day >= 0 ? s.plan.target_day : pet::day_of(t) + 12 * 7;
  set_text(set_ui.date.value, "%s", date_text(target));
  if (!p.active) {
    set_text(set_ui.plan_note, "The plan starts at your first weigh-in");
    lv_obj_set_style_text_color(set_ui.plan_note, col::dim(), 0);
  } else if (pace_mode) {
    set_text(set_ui.plan_note, "Goal reached around %s", date_text(p.goal_day));
    lv_obj_set_style_text_color(set_ui.plan_note, col::dim(), 0);
  } else if (p.capped) {
    set_text(set_ui.plan_note, "Too fast: capped at %.1f kg/wk, done by %s", p.pace, date_text(p.goal_day));
    lv_obj_set_style_text_color(set_ui.plan_note, col::gold(), 0);
  } else {
    set_text(set_ui.plan_note, "That needs %.1f kg a week", p.pace);
    lv_obj_set_style_text_color(set_ui.plan_note, col::dim(), 0);
  }

  if (s.settings.sound != lv_obj_has_state(set_ui.sound_sw, LV_STATE_CHECKED)) {
    if (s.settings.sound) lv_obj_add_state(set_ui.sound_sw, LV_STATE_CHECKED);
    else lv_obj_remove_state(set_ui.sound_sw, LV_STATE_CHECKED);
  }
  set_text(set_ui.brightness.value, "%d / %d", s.settings.brightness, B::kBrightnessLevels);
  set_text(set_ui.focus.value, "%d min", s.settings.focus_minutes);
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
  if (ring_ui.stroke > 200 && game().st.alarm.ringing) {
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
  ring_ui.root = overlay("alarm");
  ring_ui.time = label(ring_ui.root, &lv_font_montserrat_48, col::text());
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
}

void alarm_overlay_refresh() {
  const pet::Game& g = game();
  show(ring_ui.root, g.st.alarm.ringing);
  if (!g.st.alarm.ringing) return;
  lv_obj_move_foreground(ring_ui.root);
  set_text(ring_ui.time, "%s", clock_text(pet::minute_of_day(now())));
  char name[32];
  std::snprintf(name, sizeof name, "cat_sleep_s%d", g.st.shown_stage);
  set_sprite(ring_ui.cat, name);
}

// ================================================================== registry

void pages_create(lv_obj_t* tv) {
  wt_create(add_tile(tv, kPageWeighIn, 0, (lv_dir_t)(LV_DIR_RIGHT | LV_DIR_BOTTOM)));
  plan_create(add_tile(tv, kPageWeighIn, 1, LV_DIR_TOP));
  act_create(add_tile(tv, kPageActivity, 0, LV_DIR_HOR));
  tasks_create(add_tile(tv, kPageTasks, 0, LV_DIR_HOR));
  alarm_create(add_tile(tv, kPageAlarm, 0, LV_DIR_HOR));
  settings_create(add_tile(tv, kPageSettings, 0, LV_DIR_LEFT));
}

void pages_refresh(int page, int row) {
  // Only the visible page and its neighbours (seen while swiping) need fresh data.
  auto near = [page](int i) { return i >= page - 1 && i <= page + 1; };
  if (near(kPageWeighIn)) {
    wt_refresh();
    if (page == kPageWeighIn) plan_refresh();
  }
  (void)row;
  if (near(kPageActivity)) act_refresh();
  if (near(kPageTasks)) tasks_refresh();
  if (near(kPageAlarm)) alarm_refresh();
  if (near(kPageSettings)) settings_refresh();
}

}  // namespace ui
