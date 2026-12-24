// The heartbeat of the game: starting a new game, the once-a-second tick,
// the day logs and the event list. Each feature's own rules are in features/.
#include "game/game.hpp"

#include <algorithm>

namespace pet {

void Game::new_game(Time now) {
  state = State{}; // everything back to its starting value
  state.water_goal = balance::kWaterGoalGlasses;
  state.activity_goal = balance::kActivityGoalMin;
  state.vitamins.push_back({"Multivitamin", balance::kDefaultVitaminMin});
  state.plan.pace = balance::kDefaultPaceKgWeek;
  state.settings.focus_minutes = balance::kFocusMinutes;
  begin(now);
}

void Game::begin(Time now) {
  state.adopted_at = now;
  state.last_day = day_of(now);
  update_weekly_boss(state.last_day);
  if (state.founder) give_founder_items(); // features/catalog.cpp
  start_pantry();                          // features/pantry.cpp
  started_over_ = false;
  events_.clear();
  needs_save = true;
}

// Called about once a second, and at the start of most actions.
void Game::tick(Time now) {
  int today = day_of(now);
  if (today > state.last_day) {
    // A new day has started (or several have, if the device was off).
    // Work out the streaks for each day that ended, then forget very old days.
    for (int d = std::max(state.last_day, today - balance::kKeepDays); d < today; d++) close_day(d);
    state.last_day = today;
    auto keep = state.days.lower_bound(today - balance::kKeepDays);
    for (auto old = state.days.begin(); old != keep; ++old) {
      archive_day(old->second);                             // features/trophies.cpp: into the lifetime totals
      archived_days_ += day_lines(old->first, old->second); // save.cpp: for the day archive on the card
    }
    state.days.erase(state.days.begin(), keep);
    update_weekly_boss(today);
    emit(EventType::NewDay, today);
  }

  if (week_of_day(state.last_day) != state.featured.week) pick_featured(state.last_day); // features/catalog.cpp

  // Each feature checks its own reminders and timers.
  tick_season(now);            // features/seasons.cpp (first: a new season starts its track before any XP)
  tick_water(now);             // features/water.cpp
  tick_vitamins(now);          // features/vitamins.cpp
  tick_weigh_in_reminder(now); // features/weight.cpp
  tick_tasks(now);             // features/tasks.cpp
  tick_alarm(now);             // features/alarm.cpp
  tick_activity(now);          // features/activity.cpp
  tick_activity_reminder(now); // features/activity.cpp
  tick_focus(now);             // features/focus.cpp
  tick_pomodoro(now);          // features/pomodoro.cpp
  tick_meals(now);             // features/pantry.cpp
  update_body_stage(now);      // features/weight.cpp

  // Once a minute, the trophies: focus rounds and expeditions end by themselves (features/trophies.cpp).
  int minute = (int)(now / kMinute);
  if (minute != last_trophy_check_) {
    last_trophy_check_ = minute;
    check_trophies(today);
  }
}

// ------------------------------------------------------------ day logs

DayLog& Game::edit_day(int d) {
  DayLog& log = state.days[d]; // std::map creates an empty DayLog if this day has none yet
  // Make sure there is a slot for every vitamin (one may have been added since).
  if (log.vit_minutes.size() < state.vitamins.size()) log.vit_minutes.resize(state.vitamins.size(), -1);
  return log;
}

const DayLog& Game::day(int d) const {
  static const DayLog kEmpty;
  auto found = state.days.find(d);
  if (found == state.days.end()) return kEmpty;
  return found->second;
}

// ------------------------------------------------------------ events

void Game::emit(EventType type, int value, std::string text) {
  events_.push_back({type, value, std::move(text)});
  needs_save = true;
}

std::vector<Event> Game::take_events() {
  std::vector<Event> taken;
  taken.swap(events_); // hand over the list and leave an empty one behind
  return taken;
}

// ------------------------------------------------------------ device settings

void Game::set_sound(bool on) {
  state.settings.sound = on;
  needs_save = true;
}

void Game::set_volume(SoundGroup group, int percent) {
  state.settings.volume[group] = std::clamp(percent, 0, 100);
  needs_save = true;
}

void Game::set_brightness(int level) {
  state.settings.brightness = std::clamp(level, 1, balance::kBrightnessLevels);
  needs_save = true;
}

void Game::set_turn_screen(bool on) {
  state.settings.turn_screen = on;
  needs_save = true;
}

} // namespace pet
