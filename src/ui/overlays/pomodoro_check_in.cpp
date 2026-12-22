// Focus check-in: when a focus round ends, asks which of the session's open tasks got done. Tap a task to tick
// it off (it is ticked off on the main list too) or to undo that. A task ticked off here counts for the round that
// just ended, so it earns the expedition's task bonus (when that round earned its own); the question says how much.
//   - mid-session: Next (orange) closes it, back to the break; Stop (red, a hold) ends the session
//   - after the last round: Continue starts more rounds (tap: one, hold: two) and Done closes it and goes Home. With no
//   open
//     tasks to ask about it still opens, to offer Continue, and "+ Tasks" to pick some (it steps aside while
//     Session tasks is open). Mid-session, with nothing to ask, there is no check-in.
// It opens by itself (see pomodoro_check_in() in page.hpp, called by the Focus page when a round ends), and only
// shows while no focus round runs, so it never covers the busy sign: in the break, or once the session is over.
// With breaks turned off it waits for the end of the session. Green, like the break sign it sits over.
#include "ui/page.hpp"

namespace ui {

static const int kRows = pet::balance::kPomodoroMaxTasks;
static const int kRowWidth = 320;

// ============================================================ Widgets
static lv_obj_t* s_heading;  // "Round 2 done" / "Session done"
static lv_obj_t* s_question; // "Did you finish any of these?" / "Keep going?"
static lv_obj_t* s_rows[kRows];
static ScrollHints s_hints;   // "v 2 more" / "^" while tasks are hidden below / above
static lv_obj_t* s_add_tasks; // with no tasks to ask about: open Session tasks
static lv_obj_t* s_continue;  // after the last round: Continue and Done
static lv_obj_t* s_done;
static lv_obj_t* s_next; // mid-session: Next and Stop
static lv_obj_t* s_stop;
static lv_obj_t* s_hint; // what tap and hold do: "Tap Continue for 1 more round..." / "Hold Stop to finish"

// ============================================================ Overlay state
static bool s_waiting = false;      // a check-in is waiting to be answered
static int s_round = 0;             // the round that ended
static std::vector<int> s_task_ids; // the tasks it asks about: those still open when the round ended

bool pomodoro_check_in(int round) {
  s_task_ids.clear();
  for (const pet::SessionTask& picked : game().pomodoro_tasks())
    if (picked.task->done_day == -1 && (int)s_task_ids.size() < kRows) s_task_ids.push_back(picked.task->id);
  s_round = round;
  const pet::Pomodoro& p = game().state.pomodoro;
  bool last_round = p.session_rounds > 0 && round >= p.session_rounds;
  // Nothing to ask about, and mid-session nothing to offer either: no check-in.
  s_waiting = !s_task_ids.empty() || (last_round && game().pomodoro_can_continue());
  return s_waiting;
}

static void keep_going(int rounds) {
  game().pomodoro_continue(rounds, now());
  s_waiting = false;
  toast(rounds == 1 ? std::string("1 more round") : format("%d more rounds", rounds));
}

static void tap_row(int row) {
  if (row >= (int)s_task_ids.size()) return;
  int id = s_task_ids[row];
  for (const pet::Task& task : game().state.tasks) {
    if (task.id != id) continue;
    if (task.done_day != -1)
      game().undo_task(id, now());
    else
      game().pomodoro_check_in_task(id, now());
    return;
  }
}

static void create(lv_obj_t* layer) {
  lv_obj_set_style_bg_color(layer, colors::available, 0);
  s_heading = label(layer, &lv_font_montserrat_28, colors::text);
  lv_obj_align(s_heading, LV_ALIGN_TOP_MID, 0, 50);
  s_question = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_align(s_question, LV_ALIGN_TOP_MID, 0, 92);

  lv_obj_t* list = lv_obj_create(layer);
  lv_obj_remove_style_all(list);
  lv_obj_set_size(list, kRowWidth + 10, 212);
  lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 122);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(list, 6, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  for (int row = 0; row < kRows; row++) {
    s_rows[row] = button(list, "", colors::text, kRowWidth, 44);
    lv_obj_set_style_radius(s_rows[row], 14, 0);
    lv_obj_t* text = button_label(s_rows[row]);
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(text, kRowWidth - 24);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_LEFT, 0);
    on_click(s_rows[row], [row] { tap_row(row); });
  }
  s_hints = scroll_hints(list, colors::text, 44 + 6);

  s_add_tasks = button(layer, LV_SYMBOL_PLUS " Tasks", colors::tasks, kRowWidth, 44);
  lv_obj_set_style_radius(s_add_tasks, 14, 0);
  button_fill(s_add_tasks, colors::tasks, colors::ink);
  lv_obj_align(s_add_tasks, LV_ALIGN_TOP_MID, 0, 128);
  on_click(s_add_tasks, [] { open_overlay(pomodoro_tasks_overlay); });

  // Tap Continue for one more round, hold it for two.
  s_continue = button(layer, LV_SYMBOL_PLAY " Continue", colors::activity, 140, 46);
  button_fill(s_continue, colors::activity, colors::ink);
  on_lv_event(s_continue, LV_EVENT_SHORT_CLICKED, [] { keep_going(pet::balance::kPomodoroContinueRounds); });
  on_lv_event(s_continue, LV_EVENT_LONG_PRESSED, [] { keep_going(pet::balance::kPomodoroContinueHoldRounds); });
  s_done = button(layer, LV_SYMBOL_OK " Done", colors::text, 140, 46);
  button_fill(s_done, colors::text, colors::ink);
  on_click(s_done, [] { // the session is over: back to Home, where the cat shows what its trip brought back
    s_waiting = false;
    go_home();
  });

  // Mid-session. Stop is the Focus page's: red, outlined in white, and a hold.
  s_next = button(layer, LV_SYMBOL_NEXT " Next", colors::activity, 140, 46);
  button_fill(s_next, colors::activity, colors::ink);
  lv_obj_align(s_next, LV_ALIGN_TOP_MID, -76, 346);
  on_click(s_next, [] { s_waiting = false; });
  s_stop = button(layer, LV_SYMBOL_STOP " Stop", colors::text, 140, 46);
  button_fill(s_stop, colors::alert, colors::ink);
  lv_obj_align(s_stop, LV_ALIGN_TOP_MID, 76, 346);
  on_hold(s_stop, "Hold to stop the session", [] {
    game().pomodoro_stop(now()); // its pop-up says what loot was kept (notifications.cpp)
    s_waiting = false;
    go_home();
  });

  s_hint = label(layer, &lv_font_montserrat_14, colors::text);
  lv_obj_set_style_text_align(s_hint, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s_hint, LV_ALIGN_TOP_MID, 0, 400);
}

static void refresh() {
  bool session_over = game().state.pomodoro.phase == pet::PomodoroPhase::Off;
  if (session_over)
    set_text(s_heading, "Session done!");
  else
    set_text(s_heading, "Round %d done", s_round);
  const pet::balance::Reward& bonus = pet::balance::kRewardPomodoroTask;
  if (s_task_ids.empty())
    set_text(s_question, "Keep going?");
  else if (game().state.pomodoro.check_in_round > 0)
    set_text(s_question, "Finished any? +%d XP +%d coins each", bonus.xp, bonus.coins);
  else
    set_text(s_question, "Did you finish any of these?");
  show(s_add_tasks, session_over && s_task_ids.empty());
  bool can_continue = session_over && game().pomodoro_can_continue();
  show(s_continue, can_continue);
  show(s_done, session_over);
  show(s_next, !session_over);
  show(s_stop, !session_over);
  lv_obj_align(s_continue, LV_ALIGN_TOP_MID, -76, 346);
  lv_obj_align(s_done, LV_ALIGN_TOP_MID, can_continue ? 76 : 0, 346);
  show(s_hint, !session_over || can_continue);
  if (!session_over)
    set_text(s_hint, "Hold Stop to finish");
  else
    set_text(s_hint, "Tap Continue for %d more round\nHold for %d more rounds", pet::balance::kPomodoroContinueRounds,
             pet::balance::kPomodoroContinueHoldRounds);
  for (int row = 0; row < kRows; row++) {
    const pet::Task* task = nullptr;
    if (row < (int)s_task_ids.size())
      for (const pet::Task& t : game().state.tasks)
        if (t.id == s_task_ids[row]) task = &t;
    show(s_rows[row], task != nullptr);
    if (!task) continue;
    bool done = task->done_day != -1;
    set_text(button_label(s_rows[row]), "%s  %s", done ? LV_SYMBOL_OK : "  ", task->title.c_str());
    set_text_color(button_label(s_rows[row]), done ? colors::vitamins : colors::text);
    set_border_color(s_rows[row], done ? colors::vitamins : colors::text);
  }
  refresh_scroll_hints(s_hints);
}

static bool check_in_waiting() {
  return s_waiting && !game().pomodoro_busy() && !overlay_open(); // steps aside for Session tasks
}

const Overlay pomodoro_check_in_overlay = {
    .name = "Focus check-in",
    .create = create,
    .refresh = refresh,
    .show_when = check_in_waiting,
};

} // namespace ui
