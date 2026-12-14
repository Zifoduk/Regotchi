// Vitamins: each dose has a time of day. The Home button takes the next one;
// a reminder pops up when a dose is due. Missed doses lower health (see cat.cpp).
#include "game/game.hpp"

namespace pet {

void Game::take_vitamin(int index, Time now) {
  tick(now);
  if (index < 0 || index >= (int)state.vitamins.size()) return;
  int d = day_of(now);
  DayLog& today = edit_day(d);
  if (today.took_vitamin(index)) return;  // already taken today
  today.vit_minutes[index] = day_minute(now);
  give_reward(d, balance::kRewardVitamin);
  emit(EventType::PillTaken, index, state.vitamins[index].name);
  check_goals(now);
}

int Game::take_next_vitamin(Time now) {
  int index = next_vitamin(now);
  if (index >= 0) take_vitamin(index, now);
  return index;
}

void Game::undo_vitamin(int index, Time now) {
  if (index < 0 || index >= (int)state.vitamins.size()) return;
  int d = day_of(now);
  DayLog& today = edit_day(d);
  if (!today.took_vitamin(index)) return;
  today.vit_minutes[index] = -1;
  take_back_reward(d, balance::kRewardVitamin);
  emit(EventType::VitaminUndone, index, state.vitamins[index].name);
}

// The untaken dose with the earliest time, or -1 if all are taken.
int Game::next_vitamin(Time now) const {
  const DayLog& today = day(day_of(now));
  int best = -1;
  for (int i = 0; i < (int)state.vitamins.size(); i++) {
    if (today.took_vitamin(i)) continue;
    if (best < 0 || state.vitamins[i].minute < state.vitamins[best].minute) best = i;
  }
  return best;
}

bool Game::vitamin_due(Time now) const {
  int index = next_vitamin(now);
  return index >= 0 && day_minute(now) >= state.vitamins[index].minute;
}

int Game::vitamins_taken(Time now) const {
  const DayLog& today = day(day_of(now));
  int taken = 0;
  for (int i = 0; i < (int)state.vitamins.size(); i++)
    if (today.took_vitamin(i)) taken++;
  return taken;
}

void Game::set_vitamin_minute(int index, int minute) {
  if (index < 0 || index >= (int)state.vitamins.size()) return;
  const int kMinutesPerDay = 24 * 60;
  state.vitamins[index].minute = ((minute % kMinutesPerDay) + kMinutesPerDay) % kMinutesPerDay;  // wrap to 00:00..23:59
  needs_save = true;
}

// Once a second: remind about each dose when its time comes (once a day).
void Game::tick_vitamins(Time now) {
  DayLog& today = edit_day(day_of(now));
  int minute = day_minute(now);
  for (int i = 0; i < (int)state.vitamins.size(); i++) {
    bool time_has_come = minute >= state.vitamins[i].minute;
    if (time_has_come && !today.took_vitamin(i) && !bit_is_set(today.vit_reminded, i)) {
      set_bit(today.vit_reminded, i);
      emit(EventType::VitaminDue, i, state.vitamins[i].name);
    }
  }
}

}  // namespace pet
