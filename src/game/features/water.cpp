// Water: one tap logs a glass. Hydration (in cat.cpp) follows how far behind
// the day's schedule you are. From 09:00 a reminder goes off every hour until the goal is met;
// glasses past the goal earn a bonus.
//
// The hydration combo: a reminder answered with a glass within kWaterIgnoredMin keeps a run going, one left longer
// ends it, and a run of kWaterComboLength pays kRewardWaterCombo (XP and boss damage) once a day. It is worked out from
// the day's glasses and reminders, which are saved anyway, so an undo that breaks the run takes the coins back exactly.
#include <algorithm>
#include <string>

#include "game/game.hpp"

namespace pet {

bool Game::is_bonus_glass(int glass_number) const {
  return glass_number > state.water_goal && glass_number <= state.water_goal + balance::kWaterRewardExtra;
}

// Every glass up to the goal earns the normal reward, the next few a bonus, and any after that nothing.
static bool glass_earns_reward(int glass_number, int goal) {
  return glass_number <= goal + balance::kWaterRewardExtra;
}

void Game::drink(Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& today = edit_day(d);
  today.glass_minutes.push_back(day_minute(now));
  int glass = today.glasses();
  if (glass_earns_reward(glass, state.water_goal)) earn(is_bonus_glass(glass) ? Source::BonusGlass : Source::Glass, d);
  emit(EventType::Drank, today.glasses());
  if (today.earned.times[(int)Source::WaterCombo] == 0 && water_combo(d) >= balance::kWaterComboLength)
    emit(EventType::WaterCombo, earn(Source::WaterCombo, d).xp, std::to_string(balance::kWaterComboLength));
  check_goals(now);
}

bool Game::undo_drink(Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& today = edit_day(d);
  if (today.glass_minutes.empty()) return false;
  int glass = today.glasses(); // the glass being taken back
  today.glass_minutes.pop_back();
  if (glass_earns_reward(glass, state.water_goal))
    unearn(is_bonus_glass(glass) ? Source::BonusGlass : Source::Glass, d);
  emit(EventType::UndidDrink, today.glasses());
  if (today.earned.times[(int)Source::WaterCombo] > 0 && water_combo(d) < balance::kWaterComboLength)
    unearn(Source::WaterCombo, d);
  recheck_goals(d); // features/goals.cpp
  return true;
}

int Game::water_combo(int d) const {
  const DayLog& log = day(d);
  int run = 0, best = 0;
  for (int hour = 0; hour < 24; hour++) {
    if (!bit_is_set(log.water_reminded, hour)) continue; // no reminder that hour: the run neither grows nor ends
    int from = hour * 60, to = from + balance::kWaterIgnoredMin;
    bool answered = std::any_of(log.glass_minutes.begin(), log.glass_minutes.end(),
                                [&](int minute) { return minute >= from && minute < to; });
    run = answered ? run + 1 : 0;
    best = std::max(best, run);
  }
  return best;
}

void Game::set_water_goal(int glasses) {
  state.water_goal = std::clamp(glasses, balance::kWaterGoalMin, balance::kWaterGoalMax);
  needs_save = true;
}

// Once a second: a reminder at the start of every hour from 09:00 while the goal isn't met.
// Only in the first minutes of the hour, so a reminder is never already "ignored" the moment it goes off.
void Game::tick_water(Time now) {
  int minute = day_minute(now);
  if (quiet_hours(now) || minute < balance::kWaterReminderStartMin || minute % 60 >= balance::kWaterIgnoredMin) return;
  DayLog& today = edit_day(day_of(now));
  int hour = minute / 60;
  if (today.glasses() >= state.water_goal || bit_is_set(today.water_reminded, hour)) return;
  set_bit(today.water_reminded, hour);
  emit(EventType::WaterDue, state.water_goal - today.glasses());
}

} // namespace pet
