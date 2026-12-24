// Away mode: up to balance::kAwayDaysPerYear days a year, for holidays and sick days (Overhaul_plan.md, section 5.2).
// While away the cat needs no food (features/pantry.cpp), there are no quests, and the streaks wait
// (features/goals.cpp). It is separate from streak freezes and doesn't use them up.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

static int year_of_day(int d) {
  return month_of_day(d) / 12;
}

bool Game::away(int d) const {
  return state.away.from >= 0 && d >= state.away.from && d <= state.away.until;
}

int Game::away_days_left(Time now) const {
  int used = state.away.year == year_of_day(day_of(now)) ? state.away.days_used : 0;
  return std::max(0, balance::kAwayDaysPerYear - used);
}

bool Game::start_away(int days, Time now) {
  tick(now);
  int d = day_of(now);
  if (days <= 0 || days > away_days_left(now) || away(d)) return false;
  Away& a = state.away;
  if (a.year != year_of_day(d)) {
    a.year = year_of_day(d);
    a.days_used = 0;
  }
  a.from = d;
  a.until = d + days - 1;
  a.days_used += days;
  emit(EventType::AwayStarted, days);
  needs_save = true;
  return true;
}

void Game::end_away(Time now) {
  tick(now);
  int d = day_of(now);
  Away& a = state.away;
  if (!away(d)) return;
  a.days_used = std::max(0, a.days_used - (a.until - d)); // today was used; the days after it come back
  a.until = d - 1;
  if (a.until < a.from) a.from = a.until = -1;
  needs_save = true;
}

} // namespace pet
