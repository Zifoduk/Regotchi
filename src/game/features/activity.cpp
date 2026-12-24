// Activity timer: exercise only counts when it is timed live on the device.
// Start -> (pause / resume) -> finish saves the minutes; discard throws them away.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

const char* const kActivityTypes[] = {"Walk", "Weights", "Dance", "Other"};
const int kActivityTypeCount = sizeof(kActivityTypes) / sizeof(kActivityTypes[0]);

static const int kMaxSeconds = balance::kActivityMaxMinutes * 60;

bool Game::activity_running() const {
  return state.activity.active && state.activity.paused_at == 0;
}

int Game::activity_elapsed(Time now) const {
  const ActivitySession& session = state.activity;
  if (!session.active) return 0;
  Time end = session.paused_at != 0 ? session.paused_at : now; // while paused, the clock stands still
  Time seconds = end - session.start - session.paused_total;
  return (int)std::clamp<Time>(seconds, 0, kMaxSeconds);
}

void Game::activity_start(int type, Time now) {
  if (state.activity.active || type < 0 || type >= kActivityTypeCount) return;
  state.activity = ActivitySession{};
  state.activity.active = true;
  state.activity.type = type;
  state.activity.start = now;
  state.last_activity_type = type;
  emit(EventType::ActivityStarted, type, kActivityTypes[type]);
  focus_start(now); // the cat sets off on an expedition while you exercise
}

void Game::activity_pause(Time now) {
  if (!activity_running()) return;
  state.activity.paused_at = now;
  emit(EventType::ActivityPaused);
}

void Game::activity_resume(Time now) {
  ActivitySession& session = state.activity;
  if (!session.active || session.paused_at == 0) return;
  if (activity_elapsed(now) >= kMaxSeconds) return; // at the cap: the user has to finish instead
  session.paused_total += now - session.paused_at;
  session.paused_at = 0;
  emit(EventType::ActivityResumed);
}

int Game::activity_finish(Time now) {
  if (!state.activity.active) return 0;
  const ActivitySession session = state.activity; // a copy: we clear the real one next
  tick_focus(now);                                // the trip may have just finished
  focus_abort(now);                               // still out: cut short
  int minutes = activity_elapsed(now) / 60;
  state.activity = ActivitySession{};
  if (minutes < balance::kActivityMinMinutes) {
    emit(EventType::ActivityTooShort);
    return 0;
  }

  int d = day_of(session.start); // a session counts for the day it started
  DayLog& log = edit_day(d);
  log.active_minutes += minutes;
  log.activities++;
  if (log.first_activity_minute < 0) log.first_activity_minute = day_minute(session.start);

  // XP from activity stops at a daily cap; boss damage doesn't. Coins come from the expedition (focus.cpp).
  int xp_left_today = std::max(0, balance::kActivityXpDailyCap - log.activity_xp);
  int xp = std::min(minutes * balance::kActivityXpPerMinute, xp_left_today);
  log.activity_xp += xp;
  earn(Source::Activity, d, Payout{xp, 0, minutes * balance::kActivityDamagePerMinute});
  int& best = state.best_minutes[std::clamp(session.type, 0, kActivityTypeSlots - 1)];
  best = std::max(best, minutes); // the longest session of this type (features/focus.cpp celebrates beating it)
  emit(EventType::ActivityLogged, minutes, kActivityTypes[session.type]);
  check_goals(now);
  return minutes;
}

void Game::activity_discard(Time now) {
  if (!state.activity.active) return;
  focus_discard(now);
  state.activity = ActivitySession{};
  emit(EventType::ActivityDiscarded);
}

int Game::active_minutes_today(Time now) const {
  int d = day_of(now);
  int minutes = day(d).active_minutes;
  if (state.activity.active && day_of(state.activity.start) == d) minutes += activity_elapsed(now) / 60;
  return minutes;
}

void Game::set_activity_goal(int minutes) {
  state.activity_goal = std::clamp(minutes, balance::kActivityGoalMinSetting, balance::kActivityGoalMaxSetting);
  needs_save = true;
}

void Game::set_activity_minute(int minute) {
  state.activity_minute = wrap_minute(minute);
  needs_save = true;
}

// Once a second: the daily reminder at the chosen time, if the goal isn't met yet. While a timer runs it
// waits, and goes off afterwards if the goal is still short.
void Game::tick_activity_reminder(Time now) {
  if (quiet_hours(now) || state.activity.active) return;
  DayLog& today = edit_day(day_of(now));
  if (today.activity_reminded || day_minute(now) < state.activity_minute) return;
  int minutes_left = state.activity_goal - active_minutes_today(now);
  if (minutes_left <= 0) return;
  today.activity_reminded = true;
  emit(EventType::ActivityDue, minutes_left);
}

// Once a second: look after a forgotten timer.
void Game::tick_activity(Time now) {
  ActivitySession& session = state.activity;
  if (!session.active) return;
  bool paused = session.paused_at != 0;
  if (paused && now - session.paused_at >= balance::kActivityAutoFinishPausedMin * kMinute) {
    activity_finish(now); // paused and forgotten: keep what was done
  } else if (!paused && activity_elapsed(now) >= kMaxSeconds) {
    session.paused_at = now; // running for hours: pause it and let the user decide
    emit(EventType::ActivityCapped, balance::kActivityMaxMinutes);
  }
}

} // namespace pet
