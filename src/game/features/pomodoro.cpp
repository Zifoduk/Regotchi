// Focus sessions: a pomodoro timer. A session is a number of focus rounds with a break after each (a long one
// every few rounds); breaks can be turned off. The rounds run on the game clock, so a session carries on
// through a restart. Tasks from the main list can be picked for the session or for one round: they stay real
// tasks, so ticking one off here counts on the Tasks page, for the streak and for the rewards too.
//
// The cat goes on an expedition for the session. With focus rounds of balance::kPomodoroBonusMinMinutes or more
// it brings back bonuses: one for each focus round run to the end, one for each session task ticked off in a
// focus round (or in that round's check-in). Breaks earn nothing. Skipping a focus round takes back every bonus
// so far and costs a penalty on top; skipping a break costs nothing.
// When the session ends, Home shows what the trip did and earned.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

// "+20 XP  +8 coins", for the bonus and penalty pop-ups.
static std::string reward_text(const char* sign, int xp, int coins) {
  return std::string(sign) + std::to_string(xp) + " XP  " + sign + std::to_string(coins) + " coins";
}

void Game::pomodoro_start(Time now) {
  if (state.pomodoro.phase != PomodoroPhase::Off) return;
  tick(now);
  // Tasks ticked off since the last session (in its check-in, or on the Tasks page) are not part of this one.
  std::vector<PomodoroTask>& tasks = state.pomodoro.tasks;
  tasks.erase(std::remove_if(tasks.begin(), tasks.end(),
                             [&](const PomodoroTask& picked) {
                               for (const Task& task : state.tasks)
                                 if (task.id == picked.task_id) return task.done_day != -1;
                               return true; // no such task
                             }),
              tasks.end());
  state.pomodoro.session_rounds = state.pomodoro.rounds;
  state.pomodoro.report = TripReport{}; // the cat sets off on a new expedition
  state.pomodoro.bonus_task_ids.clear();
  if (state.trip_unread == TripKind::Focus) state.trip_unread = TripKind::None;
  pomodoro_begin_focus(1, now);
}

void Game::pomodoro_pause(Time now) {
  Pomodoro& session = state.pomodoro;
  if (session.phase == PomodoroPhase::Off || session.paused_at != 0) return;
  session.paused_at = now;
  needs_save = true;
}

void Game::pomodoro_resume(Time now) {
  Pomodoro& session = state.pomodoro;
  if (session.phase == PomodoroPhase::Off || session.paused_at == 0) return;
  session.phase_end += now - session.paused_at; // the pause doesn't count
  session.paused_at = 0;
  needs_save = true;
}

bool Game::pomodoro_can_skip() const {
  const Pomodoro& session = state.pomodoro;
  if (session.phase == PomodoroPhase::Break) return true;
  if (session.phase != PomodoroPhase::Focus) return false;
  return session.session_rounds == 0 || session.round < session.session_rounds; // the last round only stops
}

void Game::pomodoro_skip(Time now) {
  if (!pomodoro_can_skip()) return;
  Pomodoro& session = state.pomodoro;
  if (session.phase == PomodoroPhase::Break) {
    pomodoro_begin_focus(session.round + 1, now);
    return;
  }
  Time left = session.phase_end - (session.paused_at != 0 ? session.paused_at : now);
  Time focused = session.focus_minutes * kMinute - std::max<Time>(0, left);
  pomodoro_finish_focus(now, std::max<Time>(0, focused), true);
}

bool Game::pomodoro_can_continue() const {
  const Pomodoro& session = state.pomodoro;
  return session.session_rounds > 0 && session.round > 0 && session.session_rounds < balance::kPomodoroSessionRoundsMax;
}

void Game::pomodoro_continue(int rounds, Time now) {
  if (!pomodoro_can_continue() || rounds <= 0) return;
  Pomodoro& session = state.pomodoro;
  session.session_rounds = std::min(session.session_rounds + rounds, balance::kPomodoroSessionRoundsMax);
  needs_save = true;
  if (session.phase == PomodoroPhase::Off) { // the session had ended: on with the next round
    tick(now);
    pomodoro_begin_focus(session.round + 1, now);
  }
}

// Stopped by hand: the round running doesn't count.
void Game::pomodoro_stop(Time) {
  if (state.pomodoro.phase == PomodoroPhase::Off) return;
  const TripReport& report = state.pomodoro.report;
  bool loot = report.xp > 0 || report.coins > 0;
  emit(EventType::PomodoroStopped, report.coins,
       loot ? "loot kept  " + reward_text("+", report.xp, report.coins) : std::string("no loot"));
  pomodoro_end_session();
}

void Game::pomodoro_set_task(int task_id, int round) {
  std::vector<PomodoroTask>& tasks = state.pomodoro.tasks;
  auto found = std::find_if(tasks.begin(), tasks.end(), [&](const PomodoroTask& t) { return t.task_id == task_id; });
  if (round < 0) {
    if (found == tasks.end()) return;
    tasks.erase(found);
    needs_save = true;
    return;
  }
  if (found != tasks.end()) {
    found->round = round;
    needs_save = true;
    return;
  }
  // Only an open task can join, and the session has room for so many.
  auto task = std::find_if(state.tasks.begin(), state.tasks.end(), [&](const Task& t) { return t.id == task_id; });
  if (task == state.tasks.end() || task->done_day != -1) return;
  if ((int)tasks.size() >= balance::kPomodoroMaxTasks) return;
  tasks.push_back({task_id, round});
  needs_save = true;
}

int Game::pomodoro_seconds_left(Time now) const {
  const Pomodoro& session = state.pomodoro;
  if (session.phase == PomodoroPhase::Off) return 0;
  Time at = session.paused_at != 0 ? session.paused_at : now;
  return (int)std::max<Time>(0, session.phase_end - at);
}

bool Game::pomodoro_busy() const {
  return state.pomodoro.phase == PomodoroPhase::Focus;
}

int Game::pomodoro_task_round(int task_id) const {
  for (const PomodoroTask& t : state.pomodoro.tasks)
    if (t.task_id == task_id) return t.round;
  return -1;
}

int Game::pomodoro_planning_round() const {
  const Pomodoro& session = state.pomodoro;
  if (session.phase == PomodoroPhase::Focus) return session.round;
  if (session.phase == PomodoroPhase::Break) return session.round + 1;
  return 1;
}

std::vector<SessionTask> Game::pomodoro_tasks() const {
  int planning = pomodoro_planning_round();
  std::vector<SessionTask> list;
  for (const PomodoroTask& picked : state.pomodoro.tasks) {
    if (picked.round > planning) continue; // set for a later round
    for (const Task& task : state.tasks)
      if (task.id == picked.task_id) list.push_back({&task, picked.round});
  }
  // Open first, then done. Among each: this round's, then earlier rounds' (still open), then the whole session's.
  auto group = [&](const SessionTask& t) {
    int order = t.round == planning ? 0 : t.round > 0 ? 1 : 2;
    return (t.task->done_day != -1 ? 3 : 0) + order;
  };
  std::stable_sort(list.begin(), list.end(),
                   [&](const SessionTask& a, const SessionTask& b) { return group(a) < group(b); });
  return list;
}

std::vector<const Task*> Game::pomodoro_candidates(Time now) const {
  std::vector<const Task*> list;
  for (const Task* task : tasks_today(now))
    if (task->done_day == -1) list.push_back(task);
  for (const PomodoroTask& picked : state.pomodoro.tasks) {
    for (const Task& task : state.tasks) {
      if (task.id != picked.task_id) continue;
      if (std::find(list.begin(), list.end(), &task) == list.end()) list.push_back(&task);
    }
  }
  return list;
}

void Game::set_pomodoro_focus(int minutes) {
  state.pomodoro.focus_minutes =
      std::clamp(minutes, balance::kPomodoroFocusMinSetting, balance::kPomodoroFocusMaxSetting);
  needs_save = true;
}

void Game::set_pomodoro_break(int minutes) {
  state.pomodoro.break_minutes = std::clamp(minutes, 0, balance::kPomodoroBreakMaxSetting);
  needs_save = true;
}

void Game::set_pomodoro_long_break(int minutes) {
  state.pomodoro.long_break_minutes = std::clamp(minutes, 0, balance::kPomodoroLongBreakMaxSetting);
  needs_save = true;
}

void Game::set_pomodoro_long_break_every(int rounds) {
  state.pomodoro.long_break_every =
      std::clamp(rounds, balance::kPomodoroLongBreakEveryMin, balance::kPomodoroLongBreakEveryMax);
  needs_save = true;
}

void Game::set_pomodoro_rounds(int rounds) {
  state.pomodoro.rounds = std::clamp(rounds, 0, balance::kPomodoroRoundsMaxSetting);
  needs_save = true;
}

// Once a second: move on to the next phase when this one is over. The next phase starts now (not when the last
// one should have ended), so a device that was off for hours moves on one phase instead of racing through many.
void Game::tick_pomodoro(Time now) {
  Pomodoro& session = state.pomodoro;
  if (session.phase == PomodoroPhase::Off || session.paused_at != 0 || now < session.phase_end) return;
  if (session.phase == PomodoroPhase::Break) {
    pomodoro_begin_focus(session.round + 1, now);
    return;
  }
  pomodoro_finish_focus(now, session.focus_minutes * kMinute, false);
}

// A focus round is over (its time ran out, or it was skipped after `focused`): it counts for today. Run to the end
// it earns the round bonus; skipped, it takes back the trip's bonuses and costs a penalty. Then the break, the
// next round if breaks are off, or the end of the session after its last round.
void Game::pomodoro_finish_focus(Time now, Time focused, bool skipped) {
  Pomodoro& session = state.pomodoro;
  TripReport& report = session.report;
  int finished = session.round;
  int d = day_of(now);
  DayLog& today = edit_day(d);
  today.pomodoro_rounds++;
  today.pomodoro_minutes += (int)(focused / kMinute);
  report.minutes += (int)(focused / kMinute);
  session.paused_at = 0;
  session.check_in_round = 0;
  needs_save = true;
  if (skipped) {
    int lost_xp = report.xp + balance::kPomodoroSkipPenalty.xp;
    int lost_coins = report.coins + balance::kPomodoroSkipPenalty.coins;
    take_back_reward(d, {report.xp, report.coins, report.damage}); // every bonus so far
    take_back_reward(d, balance::kPomodoroSkipPenalty);
    report.xp = report.coins = report.damage = 0;
    report.lost_xp += balance::kPomodoroSkipPenalty.xp;
    report.lost_coins += balance::kPomodoroSkipPenalty.coins;
    report.skips++;
    session.bonus_task_ids.clear(); // their bonuses are gone: undoing them takes back only the task's reward
    emit(EventType::PomodoroSkipped, report.skips, reward_text("-", lost_xp, lost_coins));
  } else if (pomodoro_bonus_on()) {
    const balance::Reward& bonus = balance::kRewardPomodoroRound;
    give_reward(d, bonus);
    report.rounds++;
    report.xp += bonus.xp;
    report.coins += bonus.coins;
    report.damage += bonus.damage;
    session.check_in_round = finished; // its check-in may still earn task bonuses
    emit(EventType::PomodoroRoundBonus, bonus.coins, reward_text("+", bonus.xp, bonus.coins));
  }
  emit(EventType::PomodoroFocusDone, finished);
  if (session.session_rounds > 0 && finished >= session.session_rounds) {
    pomodoro_end_session();
    emit(EventType::PomodoroSessionDone, finished);
    return;
  }
  int break_minutes = pomodoro_break_after(finished);
  if (break_minutes <= 0) { // breaks are off: straight into the next round
    pomodoro_begin_focus(finished + 1, now);
    return;
  }
  session.phase = PomodoroPhase::Break;
  session.phase_start = now;
  session.phase_end = now + break_minutes * kMinute;
  emit(EventType::PomodoroBreakStarted, break_minutes);
}

void Game::pomodoro_begin_focus(int round, Time now) {
  Pomodoro& session = state.pomodoro;
  session.phase = PomodoroPhase::Focus;
  session.round = round;
  session.phase_start = now;
  session.phase_end = now + session.focus_minutes * kMinute;
  session.paused_at = 0;
  session.check_in_round = 0; // the last round's check-in is over
  needs_save = true;
  emit(EventType::PomodoroFocusStarted, round);
}

// The session is over. Tasks done are dropped from it; open ones stay, for the whole of the next session.
// `round` keeps the last round, so Continue can carry on from it.
void Game::pomodoro_end_session() {
  Pomodoro& session = state.pomodoro;
  session.phase = PomodoroPhase::Off;
  session.paused_at = 0;
  std::vector<PomodoroTask> still_open;
  for (const PomodoroTask& picked : session.tasks) {
    for (const Task& task : state.tasks)
      if (task.id == picked.task_id && task.done_day == -1) still_open.push_back({picked.task_id, 0});
  }
  session.tasks = still_open;
  needs_save = true;
  state.trip_unread = TripKind::Focus; // the cat is home: Home shows what the trip brought back
  emit(EventType::TripDone, (int)TripKind::Focus);
}

bool Game::pomodoro_bonus_on() const {
  return state.pomodoro.focus_minutes >= balance::kPomodoroBonusMinMinutes;
}

static bool in_session(const Pomodoro& session, int task_id) {
  for (const PomodoroTask& picked : session.tasks)
    if (picked.task_id == task_id) return true;
  return false;
}

// A session task was just ticked off. In a focus round, or in the check-in of a round that earned its bonus, it
// earns the task bonus. Anywhere else in a break it earns nothing.
void Game::pomodoro_task_bonus(int task_id, Time now, bool from_check_in) {
  Pomodoro& session = state.pomodoro;
  bool in_round = session.phase == PomodoroPhase::Focus;
  bool in_check_in = from_check_in && !in_round && session.check_in_round > 0;
  if (!(in_round || in_check_in) || !pomodoro_bonus_on() || !in_session(session, task_id)) return;
  if (std::find(session.bonus_task_ids.begin(), session.bonus_task_ids.end(), task_id) != session.bonus_task_ids.end())
    return;
  const balance::Reward& bonus = balance::kRewardPomodoroTask;
  give_reward(day_of(now), bonus);
  session.bonus_task_ids.push_back(task_id);
  session.report.tasks++;
  session.report.xp += bonus.xp;
  session.report.coins += bonus.coins;
  session.report.damage += bonus.damage;
  emit(EventType::PomodoroTaskBonus, bonus.coins, reward_text("+", bonus.xp, bonus.coins));
}

// A task was undone: if it earned a bonus, take that back too.
void Game::pomodoro_undo_task_bonus(int task_id, Time now) {
  Pomodoro& session = state.pomodoro;
  auto found = std::find(session.bonus_task_ids.begin(), session.bonus_task_ids.end(), task_id);
  if (found == session.bonus_task_ids.end()) return;
  session.bonus_task_ids.erase(found);
  const balance::Reward& bonus = balance::kRewardPomodoroTask;
  take_back_reward(day_of(now), bonus);
  session.report.tasks--;
  session.report.xp -= bonus.xp;
  session.report.coins -= bonus.coins;
  session.report.damage -= bonus.damage;
}

// Only the check-in calls this: outside it, a task ticked off in a break earns no bonus.
void Game::pomodoro_check_in_task(int task_id, Time now) {
  complete_task(task_id, now); // in a focus round this already earns the bonus
  for (const Task& task : state.tasks)
    if (task.id == task_id && task.done_day != -1) pomodoro_task_bonus(task_id, now, true);
}

void Game::dismiss_trip_report() {
  if (state.trip_unread == TripKind::None) return;
  state.trip_unread = TripKind::None;
  needs_save = true;
}

int Game::pomodoro_break_after(int round) const {
  const Pomodoro& session = state.pomodoro;
  bool long_one =
      session.long_break_minutes > 0 && session.long_break_every > 0 && round % session.long_break_every == 0;
  return long_one ? session.long_break_minutes : session.break_minutes;
}

} // namespace pet
