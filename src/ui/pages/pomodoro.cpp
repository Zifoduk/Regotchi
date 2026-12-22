// Focus: a pomodoro timer that is also a sign for the people around your desk. Two views:
//   - before a session: the settings in one line, today's rounds, the session's tasks, Start, and Setup (the
//     Focus setup overlay)
//   - during one: the whole screen turns red with BUSY while a focus round runs, and green with BREAK in a
//     break, over the time left, the tasks, then Pause (orange; Go, green, while paused), Skip (orange, a hold: to
//     the break, or from the break to the next round; not in the last round) and Stop (red, a hold), with a line
//     under them saying what the holds do
// Both views list the tasks picked for the session: tap one to tick it off (it is a task on the main list too).
// "+ Tasks" above the list, always in view, opens Session tasks to pick more. When the screen dims only a big
// sign (BUSY or BREAK), the round and the clock stay, readable from across the room.
// During a session the device comes back here, not to Home, after a minute untouched (ui::go_resting). When the
// session is over (stopped, or its last round done and the check-in closed) the device goes Home, where the cat
// shows what its expedition brought back.
// The cat goes on an expedition for the session: a gold line at the top shows its loot so far, with a line under
// it once a focus round has been skipped saying what skips cost, and each bonus flies up into it. While Stop or
// Skip is held, the loot line says what letting go now does to the loot. Before a session a line under Setup says
// whether the rounds are long enough for bonuses.
#include "ui/page.hpp"

namespace ui {

static const int kRows = pet::balance::kPomodoroMaxTasks;
static const int kRowHeight = 36;
static const int kRowGap = 6;
static const int kRowWidth = 300;
// Where "+ Tasks" and the scrolling list below it sit in each view (the list holds rows of kRowHeight + kRowGap).
static const int kIdlePickTop = 130, kIdleListRows = 3;
static const int kLivePickTop = 202, kLiveListRows = 2;
static const int kSignScale = 563; // the dimmed face's BUSY / BREAK: 2.2 x 48 px (256 = 1 x)

// ============================================================ Widgets
static lv_obj_t* s_sign; // the whole screen's colour during a session: red (busy) or green (break)
static lv_obj_t* s_title;

static lv_obj_t* s_idle; // before a session
static lv_obj_t* s_plan; // "25 min focus  -  5 min break  -  4 rounds"
static lv_obj_t* s_today;
static lv_obj_t* s_bonus_note; // "Expedition bonuses on" / "Bonuses need 15+ min rounds"

static lv_obj_t* s_live;   // during a session
static lv_obj_t* s_status; // BUSY / BREAK
static lv_obj_t* s_round;  // "Round 2 of 4"
static lv_obj_t* s_clock;
static lv_obj_t* s_controls; // a row of buttons: Pause, Skip, Stop
static lv_obj_t* s_pause;
static lv_obj_t* s_skip;
static lv_obj_t* s_hint;    // "Hold Skip to end the round" / "Hold Stop to finish"
static lv_obj_t* s_loot;    // the expedition's loot so far: "Loot  +40 XP  +16 coins"
static lv_obj_t* s_skipped; // under it once a focus round is skipped: "1 skipped  -15 XP  -6 coins"

// ============================================================ Page state
// The button held down right now: the loot line says what letting go of it will do to the loot.
enum class Holding { None, Skip, Stop };
static Holding s_holding = Holding::None;
static bool s_check_in_coming = false; // the round that just ended has a check-in to show

static void watch_press(lv_obj_t* button, Holding which) {
  on_lv_event(button, LV_EVENT_PRESSED, [which] { s_holding = which; });
  on_lv_event(button, LV_EVENT_RELEASED, [] { s_holding = Holding::None; });
  on_lv_event(button, LV_EVENT_PRESS_LOST, [] { s_holding = Holding::None; });
}

static lv_obj_t* s_pick;         // "+ Tasks": pick tasks for the session
static lv_obj_t* s_list;         // the session's tasks
static lv_obj_t* s_rows[kRows];  // one button per task
static int s_row_task_id[kRows]; // which task each row shows (0 = none)
static ScrollHints s_hints;      // "v 2 more" / "^" while tasks are hidden below / above

static void tap_row(int row) {
  int id = s_row_task_id[row];
  if (id <= 0) return;
  for (const pet::Task& task : game().state.tasks) {
    if (task.id != id) continue;
    if (task.done_day != -1) {
      game().undo_task(id, now());
    } else {
      game().complete_task(id, now());
      toast_undo("Done: " + task.title, [id] { game().undo_task(id, now()); });
    }
    return;
  }
}

static void create_idle_view(lv_obj_t* tile) {
  s_idle = container(tile);
  s_plan = label(s_idle, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_plan, LV_ALIGN_TOP_MID, 0, 74);
  s_today = label(s_idle, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_today, LV_ALIGN_TOP_MID, 0, 96);

  lv_obj_t* start = button(s_idle, LV_SYMBOL_PLAY "  Start focus", colors::busy, 220, 60);
  button_fill(start, colors::busy, colors::text);
  lv_obj_align(start, LV_ALIGN_TOP_MID, 0, 300);
  on_click(start, [] { game().pomodoro_start(now()); });

  lv_obj_t* setup = button(s_idle, LV_SYMBOL_SETTINGS "  Setup", colors::accent, 150, 44);
  lv_obj_align(setup, LV_ALIGN_TOP_MID, 0, 372);
  on_click(setup, [] { open_overlay(pomodoro_setup_overlay); });

  s_bonus_note = label(s_idle, &lv_font_montserrat_14, colors::gold);
  lv_obj_align(s_bonus_note, LV_ALIGN_TOP_MID, 0, 422);
}

// A dark rounded box behind a label, so gold text reads on the red and the green sign.
static void pill(lv_obj_t* text) {
  lv_obj_set_style_bg_color(text, colors::panel, 0);
  lv_obj_set_style_bg_opa(text, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(text, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_pad_hor(text, 14, 0);
  lv_obj_set_style_pad_ver(text, 4, 0);
}

static void set_y_offset(void* widget, int32_t y) {
  lv_obj_set_style_translate_y((lv_obj_t*)widget, y, 0);
}

static void set_opacity(void* widget, int32_t opa) {
  lv_obj_set_style_opa((lv_obj_t*)widget, (lv_opa_t)opa, 0);
}

// A bonus (gold) or a loss (white) flies up from the task list into the loot line, so it can't be missed.
static void float_amount(const std::string& text, lv_color_t color) {
  if (screen_dimmed() || lv_obj_has_flag(s_live, LV_OBJ_FLAG_HIDDEN)) return;
  lv_obj_t* amount = label(s_live, &lv_font_montserrat_28, color);
  set_text(amount, "%s", text.c_str());
  lv_obj_remove_flag(amount, LV_OBJ_FLAG_CLICKABLE);
  pill(amount);
  lv_obj_set_style_border_color(amount, color, 0);
  lv_obj_set_style_border_width(amount, 2, 0);
  lv_obj_align(amount, LV_ALIGN_TOP_MID, 0, 220);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, amount);
  lv_anim_set_exec_cb(&a, set_y_offset);
  lv_anim_set_values(&a, 0, -190);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
  lv_anim_set_duration(&a, 1600);
  lv_anim_start(&a);
  lv_anim_t fade;
  lv_anim_init(&fade);
  lv_anim_set_var(&fade, amount);
  lv_anim_set_exec_cb(&fade, set_opacity);
  lv_anim_set_values(&fade, LV_OPA_COVER, LV_OPA_TRANSP);
  lv_anim_set_delay(&fade, 1300);
  lv_anim_set_duration(&fade, 300);
  lv_anim_set_deleted_cb(&fade, [](lv_anim_t* done) { lv_obj_delete((lv_obj_t*)done->var); });
  lv_anim_start(&fade);
}

static void create_live_view(lv_obj_t* tile) {
  s_live = container(tile);
  s_status = label(s_live, &lv_font_montserrat_48, colors::text);
  lv_obj_set_style_transform_pivot_x(s_status, LV_PCT(50), 0);
  lv_obj_set_style_transform_pivot_y(s_status, LV_PCT(50), 0);
  s_round = label(s_live, &lv_font_montserrat_16, colors::text);
  s_clock = label(s_live, &lv_font_montserrat_48, colors::text);

  // A row that closes up when Skip is hidden (in the last round).
  s_controls = lv_obj_create(s_live);
  lv_obj_remove_style_all(s_controls);
  lv_obj_set_size(s_controls, 340, 48);
  lv_obj_align(s_controls, LV_ALIGN_TOP_MID, 0, 328);
  lv_obj_set_flex_flow(s_controls, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(s_controls, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(s_controls, 8, 0);
  lv_obj_remove_flag(s_controls, LV_OBJ_FLAG_SCROLLABLE);

  s_pause = button(s_controls, "", colors::activity, 104, 44);
  on_click(s_pause, [] {
    if (game().state.pomodoro.paused_at != 0)
      game().pomodoro_resume(now());
    else
      game().pomodoro_pause(now());
  });
  s_skip = button(s_controls, LV_SYMBOL_NEXT " Skip", colors::activity, 104, 44);
  on_hold(s_skip, "Hold to skip", [] { game().pomodoro_skip(now()); });
  watch_press(s_skip, Holding::Skip);
  // Red, but a lighter red than the busy sign, and outlined in white so it stands out on it.
  lv_obj_t* stop = button(s_controls, LV_SYMBOL_STOP " Stop", colors::text, 104, 44);
  button_fill(stop, colors::alert, colors::ink);
  on_hold(stop, "Hold to stop the session", [] {
    game().pomodoro_stop(now()); // its pop-up: notifications.cpp
    go_home();                   // where the cat shows what its trip brought back
  });
  watch_press(stop, Holding::Stop);

  s_hint = label(s_live, &lv_font_montserrat_16, colors::text);
  lv_obj_set_style_text_align(s_hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s_hint, LV_ALIGN_TOP_MID, 0, 382);

  s_loot = label(s_live, &lv_font_montserrat_16, colors::gold);
  pill(s_loot);
  lv_obj_align(s_loot, LV_ALIGN_TOP_MID, 0, 22);
  s_skipped = label(s_live, &lv_font_montserrat_14, colors::text);
  pill(s_skipped);
  lv_obj_set_style_pad_ver(s_skipped, 1, 0);
  lv_obj_align(s_skipped, LV_ALIGN_TOP_MID, 0, 47);
}

static void create_list(lv_obj_t* tile) {
  s_pick = button(tile, LV_SYMBOL_PLUS " Tasks", colors::tasks, kRowWidth, kRowHeight);
  lv_obj_set_style_radius(s_pick, 12, 0);
  button_fill(s_pick, colors::tasks, colors::ink);
  on_click(s_pick, [] { open_overlay(pomodoro_tasks_overlay); });

  // A vertical list that scrolls up and down; swiping sideways still changes page.
  s_list = lv_obj_create(tile);
  lv_obj_remove_style_all(s_list);
  lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(s_list, kRowGap, 0);
  lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

  for (int row = 0; row < kRows; row++) {
    s_rows[row] = button(s_list, "", colors::tasks, kRowWidth, kRowHeight);
    lv_obj_set_style_radius(s_rows[row], 12, 0);
    lv_obj_t* text = button_label(s_rows[row]);
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_DOTS); // "..." if too long
    lv_obj_set_width(text, kRowWidth - 24);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_LEFT, 0);
    on_click(s_rows[row], [row] { tap_row(row); });
  }
  s_hints = scroll_hints(s_list, colors::tasks, kRowHeight + kRowGap);
}

static void create(lv_obj_t* tile) {
  s_sign = lv_obj_create(tile); // first, so it sits behind everything else
  lv_obj_remove_style_all(s_sign);
  lv_obj_set_size(s_sign, kScreen, kScreen);
  lv_obj_set_style_bg_opa(s_sign, LV_OPA_COVER, 0);
  lv_obj_remove_flag(s_sign, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  s_title = page_title(tile, "Focus");
  create_idle_view(tile);
  create_live_view(tile);
  create_list(tile);
}

static void refresh_idle(const pet::Game& g, pet::Time t) {
  const pet::Pomodoro& p = g.state.pomodoro;
  std::string breaks = p.break_minutes > 0        ? format("%d min break", p.break_minutes)
                       : p.long_break_minutes > 0 ? std::string("long breaks only")
                                                  : std::string("no breaks");
  std::string rounds = p.rounds > 0 ? format("%d rounds", p.rounds) : std::string("until stopped");
  set_text(s_plan, "%d min focus  -  %s  -  %s", p.focus_minutes, breaks.c_str(), rounds.c_str());
  const pet::DayLog& today = g.day(pet::day_of(t));
  set_text(s_today, "Today %d rounds  -  %d min", today.pomodoro_rounds, today.pomodoro_minutes);
  bool bonus = g.pomodoro_bonus_on();
  if (bonus)
    set_text(s_bonus_note, LV_SYMBOL_GPS " Expedition bonuses on");
  else
    set_text(s_bonus_note, "Bonuses need %d+ min rounds", pet::balance::kPomodoroBonusMinMinutes);
  set_text_color(s_bonus_note, bonus ? colors::gold : colors::dim);
}

// The expedition's loot so far, and under it what skipped focus rounds have cost. While Stop or Skip is held:
// what letting go will do to the loot (Stop keeps it, skipping a focus round loses it and costs a penalty).
static void refresh_loot(const pet::Game& g, bool calm) {
  const pet::TripReport& report = g.state.pomodoro.report;
  const pet::balance::Reward& penalty = pet::balance::kPomodoroSkipPenalty;
  bool round_on = g.pomodoro_busy();
  set_border_color(s_loot, colors::panel);
  lv_obj_set_style_border_width(s_loot, 2, 0);
  if (s_holding == Holding::Stop) {
    set_text(s_loot, LV_SYMBOL_OK " Stop keeps  +%d XP  +%d coins", report.xp, report.coins);
    set_text_color(s_loot, colors::vitamins);
    set_border_color(s_loot, colors::vitamins);
    show(s_skipped, round_on && !calm);
    set_text(s_skipped, "Round %d won't count", g.state.pomodoro.round);
    return;
  }
  if (s_holding == Holding::Skip && round_on) {
    set_text(s_loot, LV_SYMBOL_WARNING " Skip loses  -%d XP  -%d coins", report.xp + penalty.xp,
             report.coins + penalty.coins);
    set_text_color(s_loot, colors::alert);
    set_border_color(s_loot, colors::alert);
    show(s_skipped, !calm);
    set_text(s_skipped, "All bonuses, plus -%d XP  -%d coins", penalty.xp, penalty.coins);
    return;
  }
  if (!g.pomodoro_bonus_on() && report.skips == 0) {
    set_text(s_loot, "No bonuses - rounds under %d min", pet::balance::kPomodoroBonusMinMinutes);
    set_text_color(s_loot, colors::text);
  } else {
    set_text(s_loot, LV_SYMBOL_GPS " Loot  +%d XP  +%d coins", report.xp, report.coins);
    set_text_color(s_loot, colors::gold);
  }
  show(s_skipped, report.skips > 0 && !calm);
  set_text(s_skipped, "%d skipped  -%d XP  -%d coins", report.skips, report.lost_xp, report.lost_coins);
}

// Awake: the sign at the top, over the tasks and controls. Dimmed: a big sign in the middle, readable from afar.
static void place_sign(bool calm) {
  lv_obj_set_style_transform_scale(s_status, calm ? kSignScale : LV_SCALE_NONE, 0);
  lv_obj_set_style_text_font(s_round, calm ? &lv_font_montserrat_20 : &lv_font_montserrat_16, 0);
  if (calm) {
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 170);
    lv_obj_align(s_round, LV_ALIGN_TOP_MID, 0, 282);
    lv_obj_align(s_clock, LV_ALIGN_TOP_MID, 0, 308);
  } else {
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 66); // under the loot and skipped lines
    lv_obj_align(s_round, LV_ALIGN_TOP_MID, 0, 124);
    lv_obj_align(s_clock, LV_ALIGN_TOP_MID, 0, 144);
  }
}

static void refresh_live(const pet::Game& g, pet::Time t, bool calm) {
  const pet::Pomodoro& p = g.state.pomodoro;
  bool busy = g.pomodoro_busy();
  bool paused = p.paused_at != 0;
  place_sign(calm);
  set_text(s_status, busy ? "BUSY" : "BREAK");
  std::string round =
      busy ? (p.session_rounds > 0 ? format("Round %d of %d", p.round, p.session_rounds) : format("Round %d", p.round))
           : format("Break  -  round %d next", p.round + 1);
  set_text(s_round, "%s%s", round.c_str(), paused ? "  -  paused" : "");
  int seconds = g.pomodoro_seconds_left(t);
  set_text(s_clock, "%02d:%02d", seconds / 60, seconds % 60);
  set_flashing(s_clock, paused);

  set_text(button_label(s_pause), paused ? LV_SYMBOL_PLAY " Go" : LV_SYMBOL_PAUSE " Pause");
  button_fill(s_pause, paused ? colors::vitamins : colors::panel, paused ? colors::ink : colors::text);
  set_border_color(s_pause, paused ? colors::vitamins : colors::activity);
  bool can_skip = g.pomodoro_can_skip();
  show(s_skip, can_skip);
  if (!can_skip)
    set_text(s_hint, "Hold Stop to finish");
  else if (busy) // skipping a focus round costs the expedition's bonuses and a penalty; a break costs nothing
    set_text(s_hint, "Skip loses all bonuses, -%d coins\nHold Stop to finish",
             pet::balance::kPomodoroSkipPenalty.coins);
  else
    set_text(s_hint, "Hold Skip to end the break\nHold Stop to finish");
  refresh_loot(g, calm);
}

// The tasks picked: "+ Tasks" first, always in view, then the list, which scrolls.
static void refresh_list(const pet::Game& g, bool running) {
  int pick_top = running ? kLivePickTop : kIdlePickTop;
  int rows = running ? kLiveListRows : kIdleListRows;
  lv_obj_align(s_pick, LV_ALIGN_TOP_MID, 0, pick_top);
  lv_obj_set_size(s_list, kRowWidth + 10, rows * (kRowHeight + kRowGap) - kRowGap);
  lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, pick_top + kRowHeight + kRowGap);

  std::vector<pet::SessionTask> list = g.pomodoro_tasks();
  for (int row = 0; row < kRows; row++) {
    if (row >= (int)list.size()) {
      show(s_rows[row], false);
      s_row_task_id[row] = 0;
      continue;
    }
    const pet::Task& task = *list[row].task;
    bool done = task.done_day != -1;
    s_row_task_id[row] = task.id;
    show(s_rows[row], true);
    std::string round = list[row].round > 0 ? format("R%d  ", list[row].round) : "";
    lv_obj_t* text = button_label(s_rows[row]);
    set_text(text, "%s  %s%s", done ? LV_SYMBOL_OK : "  ", round.c_str(), task.title.c_str());
    set_text_color(text, done ? colors::vitamins : colors::text);
    set_border_color(s_rows[row], done ? colors::vitamins : colors::tasks);
  }
  set_text(button_label(s_pick),
           list.empty() && !running ? LV_SYMBOL_PLUS " Pick tasks for this session" : LV_SYMBOL_PLUS " Tasks");
  refresh_scroll_hints(s_hints);
}

static void refresh() {
  const pet::Game& g = game();
  pet::Time t = now();
  bool running = g.state.pomodoro.phase != pet::PomodoroPhase::Off;
  bool calm = screen_dimmed(); // the dimmed face: only the sign and the clock

  show(s_sign, running);
  set_bg_color(s_sign, g.pomodoro_busy() ? colors::busy : colors::available);
  show(s_title, !running);
  show(s_idle, !running);
  show(s_live, running);
  show(s_controls, !calm);
  show(s_hint, !calm);
  show(s_loot, !calm);
  show(s_pick, !calm);
  show(s_list, !calm);
  if (running)
    refresh_live(g, t, calm);
  else
    refresh_idle(g, t);
  refresh_list(g, running);
}

// When a focus round ends, ask which of its tasks got done (the Focus check-in, shown when the sign turns green).
// Each bonus or loss floats from the loot line.
static void on_event(const pet::Event& event) {
  switch (event.type) {
  case pet::EventType::PomodoroFocusDone:
    s_check_in_coming = pomodoro_check_in(event.value);
    break;
  case pet::EventType::PomodoroSessionDone: // over on its own: Home, unless the check-in asks first (its Done goes)
    if (!s_check_in_coming && showing(pomodoro_page)) go_home();
    break;
  case pet::EventType::PomodoroRoundBonus:
  case pet::EventType::PomodoroTaskBonus:
    float_amount(format("+%d coins", event.value), colors::gold);
    break;
  case pet::EventType::PomodoroSkipped:
    float_amount(event.text, colors::text);
    break;
  default:
    break;
  }
}

const Page pomodoro_page = {
    .name = "Focus",
    .create = create,
    .refresh = refresh,
    .on_event = on_event,
    .background = "view_focus",
};

} // namespace ui
