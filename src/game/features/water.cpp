// Water: one tap logs a glass. Hydration (in cat.cpp) follows how far behind
// the day's schedule you are.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

void Game::drink(Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& today = edit_day(d);
  today.glass_minutes.push_back(day_minute(now));
  // Glasses well past the goal still count, but stop giving rewards.
  if (today.glasses() <= state.water_goal + balance::kWaterRewardExtra) give_reward(d, balance::kRewardGlass);
  emit(EventType::Drank, today.glasses());
  check_goals(now);
}

bool Game::undo_drink(Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& today = edit_day(d);
  if (today.glass_minutes.empty()) return false;
  int glasses_before = today.glasses();
  today.glass_minutes.pop_back();
  if (glasses_before <= state.water_goal + balance::kWaterRewardExtra) take_back_reward(d, balance::kRewardGlass);
  emit(EventType::UndidDrink, today.glasses());
  return true;
}

void Game::set_water_goal(int glasses) {
  state.water_goal = std::clamp(glasses, balance::kWaterGoalMin, balance::kWaterGoalMax);
  needs_save = true;
}

}  // namespace pet
