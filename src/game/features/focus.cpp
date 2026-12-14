// Focus expedition: lay the device face down and the cat goes off exploring for
// a set time (a focus timer). Pick it up early and the trip fails with no loot.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

void Game::focus_start(Time now) {
  if (state.focus.active) return;
  state.focus.active = true;
  state.focus.start = now;
  state.focus.end = now + state.settings.focus_minutes * kMinute;
  emit(EventType::FocusStarted, state.settings.focus_minutes);
}

void Game::focus_abort(Time) {
  if (!state.focus.active) return;
  state.focus.active = false;
  emit(EventType::FocusFailed);
}

void Game::focus_cancel() {
  if (!state.focus.active) return;
  state.focus.active = false;
  needs_save = true;
}

void Game::set_focus_minutes(int minutes) {
  state.settings.focus_minutes = std::clamp(minutes, balance::kFocusMinSetting, balance::kFocusMaxSetting);
  needs_save = true;
}

// Once a second: bring the cat home with its loot when the time is up.
void Game::tick_focus(Time now) {
  if (!state.focus.active || now < state.focus.end) return;
  state.focus.active = false;
  state.focus.completed++;
  give_reward(day_of(now), balance::kRewardFocus);
  emit(EventType::FocusDone, balance::kRewardFocus.coins);
}

}  // namespace pet
