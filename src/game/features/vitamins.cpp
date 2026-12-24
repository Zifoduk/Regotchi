// Vitamins: each dose has a time of day. The Home button takes the next one;
// a reminder pops up when a dose is due. Missed doses lower health (see cat.cpp). A dose within kOnTimeDoseMin of
// its time pays the on-time bonus.
#include <cstdlib>

#include "game/game.hpp"

namespace pet {

void Game::take_vitamin(int index, Time now) {
  tick(now);
  if (index < 0 || index >= (int)state.vitamins.size()) return;
  int d = day_of(now);
  DayLog& today = edit_day(d);
  if (today.took_vitamin(index)) return; // already taken today
  today.vit_minutes[index] = day_minute(now);
  earn(Source::Vitamin, d);
  if (std::abs(day_minute(now) - state.vitamins[index].minute) <= balance::kOnTimeDoseMin) {
    set_bit(today.vit_on_time, index); // on time: a bonus
    earn(Source::OnTime, d, on_time_bonus(Source::Vitamin));
  }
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
  unearn(Source::Vitamin, d);
  if (bit_is_set(today.vit_on_time, index)) {
    today.vit_on_time &= ~(1u << index);
    unearn(Source::OnTime, d, on_time_bonus(Source::Vitamin));
  }
  emit(EventType::VitaminUndone, index, state.vitamins[index].name);
  recheck_goals(d); // features/goals.cpp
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
  state.vitamins[index].minute = wrap_minute(minute);
  needs_save = true;
}

// Once a second: remind about each dose when its time comes (once a day, never in quiet hours).
void Game::tick_vitamins(Time now) {
  if (quiet_hours(now)) return;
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

} // namespace pet
