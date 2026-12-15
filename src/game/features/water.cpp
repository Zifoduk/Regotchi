// Water: one tap logs a glass. Hydration (in cat.cpp) follows how far behind
// the day's schedule you are. From 09:00 a reminder goes off every hour until the goal is met;
// glasses past the goal earn a bonus.
#include <algorithm>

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
  if (glass_earns_reward(glass, state.water_goal))
    give_reward(d, is_bonus_glass(glass) ? balance::kRewardBonusGlass : balance::kRewardGlass);
  emit(EventType::Drank, today.glasses());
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
    take_back_reward(d, is_bonus_glass(glass) ? balance::kRewardBonusGlass : balance::kRewardGlass);
  emit(EventType::UndidDrink, today.glasses());
  return true;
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

}  // namespace pet
