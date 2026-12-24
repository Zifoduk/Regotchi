// Welcome back (Documentation/Economy/Overhaul_plan.md, section 3.3): a comeback after days away is welcomed, never
// punished.
//
//  - Rested days: each day before today without a check-in (nothing done with the cat), up to
//    balance::kRestedMaxDays, counting back from yesterday. Days before the cat was adopted don't count.
//  - The rested bonus: each rested day gives up to balance::kRestedXpPerDay bonus XP today. Until it is used up,
//    habits (the soft-capped sources) pay + balance::kRestedXpPercent XP. It is worked out from the day's total of
//    habit XP (DayLog::rested_xp_base), like the soft cap, so an undo takes back exactly what it gave.
//  - The welcome-back quest: with balance::kWelcomeBackMinDays rested days, today's easy quest is "pet the cat"
//    (features/goals.cpp).
// Everything is worked out from the days before today, so it stays the same all day and needs no saving.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

int Game::rested_days(int d) const {
  int first = day_of(state.adopted_at);
  int days = 0;
  for (int k = d - 1; k >= first && days < balance::kRestedMaxDays; k--) {
    if (day(k).checked_in) break;
    days++;
  }
  return days;
}

bool Game::welcome_back(int d) const {
  return rested_days(d) >= balance::kWelcomeBackMinDays;
}

// The bonus a day's habit XP so far has given.
static int rested_bonus_for(int pool, int base) {
  return std::min(pool, base * balance::kRestedXpPercent / 100);
}

int Game::rested_xp_left(int d) const {
  int pool = rested_days(d) * balance::kRestedXpPerDay;
  return pool - rested_bonus_for(pool, day(d).rested_xp_base);
}

int Game::rested_bonus(int d, int xp) {
  int pool = rested_days(d) * balance::kRestedXpPerDay;
  if (pool == 0) return 0;
  DayLog& log = edit_day(d);
  int before = log.rested_xp_base;
  log.rested_xp_base = std::max(0, before + xp);
  return rested_bonus_for(pool, log.rested_xp_base) - rested_bonus_for(pool, before);
}

} // namespace pet
