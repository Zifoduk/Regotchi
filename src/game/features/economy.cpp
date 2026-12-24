// The economy (Documentation/Economy/Overhaul_plan.md, section 9): earning, undoing it, the wallet and levels.
//
// Every reward goes through earn() and every undo through unearn(), with a Source; balance::kSources says what
// each pays and how many times a day. The day keeps a count for each source (DayLog::earned), so an undo pays back
// exactly what was paid: the reverse of the 10th task of a day (past its cap of 8) pays back nothing, the reverse of
// the 8th pays back a task's reward. Habits' coins also have a soft cap a day (kSoftCapCoins): past it they pay
// half, worked out from the day's total so an undo pays back the same. The level comes from all the XP earned, so an
// undo takes back a level (and the star it paid) too, and coins can go below 0 if they were spent. Undoing and
// redoing never earns anything.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

// Level n -> n+1 costs kXpPerLevelStep * n XP, so level L starts at kXpPerLevelStep * L * (L - 1) / 2.
int xp_to_reach(int level) {
  return balance::kXpPerLevelStep * level * (level - 1) / 2;
}

int level_for_xp(int xp_total) {
  int level = 1;
  while (xp_total >= xp_to_reach(level + 1)) level++;
  return level;
}

int Game::level() const {
  return level_for_xp(state.wallet.xp_total);
}

int Game::xp_in_level() const {
  return state.wallet.xp_total - xp_to_reach(level());
}

int Game::xp_for_next_level() const {
  return balance::kXpPerLevelStep * level();
}

static const SourceRule& rule(Source source) {
  return balance::kSources[(int)source];
}

Payout Game::earn(Source source, int d, int count) {
  const SourceRule& r = rule(source);
  int times = edit_day(d).earned.times[(int)source];
  int paying = r.daily_cap > 0 ? std::clamp(r.daily_cap - times, 0, count) : count; // past the cap: nothing
  return pay(source, d, r.pay * paying, count);
}

Payout Game::earn(Source source, int d, Payout amount) {
  return pay(source, d, amount, 1);
}

Payout Game::unearn(Source source, int d, int count) {
  const SourceRule& r = rule(source);
  int times = edit_day(d).earned.times[(int)source];
  int after = std::max(0, times - count);
  // With a cap, only the times that paid are paid back; without one, every time paid.
  int paid_back = r.daily_cap > 0 ? std::min(times, r.daily_cap) - std::min(after, r.daily_cap) : count;
  return -pay(source, d, -(r.pay * paid_back), -std::min(count, times));
}

// The amount is what was paid (boosts included), so it is taken back as it is.
Payout Game::unearn(Source source, int d, Payout amount) {
  return -pay(source, d, -amount, edit_day(d).earned.times[(int)source] > 0 ? -1 : 0, false);
}

// The coins a day's habits pay for `raw` coins of rewards: all of them up to the soft cap, half past it.
static int soft_capped_coins(int raw) {
  int over = std::max(0, raw - balance::kSoftCapCoins);
  return raw - over + over / 2;
}

// Pays (or, with a negative payout, takes back) into the wallet and the boss, and counts it on the day. Returns what
// was paid: with the day's boosts, a habit's coins after the soft cap, and its XP with the rested bonus. A boost only
// ever starts during a day, so an undo and its redo always pay the same.
Payout Game::pay(Source source, int d, Payout payout, int times, bool boost) {
  if (boost) payout = boosted(d, source, payout); // features/pantry.cpp
  DayLog& day_log = edit_day(d);
  int i = (int)source;
  if (rule(source).soft_capped && payout.coins != 0) {
    int before = day_log.habit_coins;
    day_log.habit_coins = std::max(0, before + payout.coins);
    payout.coins = soft_capped_coins(day_log.habit_coins) - soft_capped_coins(before);
  }
  if (rule(source).soft_capped && payout.xp != 0) payout.xp += rested_bonus(d, payout.xp); // features/welcome_back.cpp
  day_log.earned.times[i] = (uint16_t)std::max(0, day_log.earned.times[i] + times);
  day_log.earned.coins[i] = (int16_t)(day_log.earned.coins[i] + payout.coins);
  int level_before = level();
  Wallet& wallet = state.wallet;
  wallet.xp_total = std::max(0, wallet.xp_total + payout.xp); // level 1 goes no lower (a skipped round's penalty)
  wallet.coins += payout.coins;
  wallet.stars += payout.stars;
  day_log.coins += payout.coins;
  needs_save = true;
  if (payout.xp > 0 || payout.coins > 0 || payout.stars > 0) {
    Event earned{EventType::Earned, i, {}, payout};
    events_.push_back(earned);
  }

  // Each level gained opens what it unlocks, and every kStarEveryLevels-th pays a star; a level taken back by an undo
  // takes its star back. (Before the boss: beating it pays its own reward, which looks after its own levels.)
  int level_after = level();
  auto level_pay = [](int level) { return Payout{0, 0, 0, level % balance::kStarEveryLevels == 0 ? 1 : 0}; };
  for (int gained = level_before + 1; gained <= level_after; gained++) {
    earn(Source::LevelUp, d, level_pay(gained));
    emit(EventType::LevelUp, gained);
    announce_unlocks(gained); // features/catalog.cpp
  }
  for (int lost = level_before; lost > level_after; lost--) unearn(Source::LevelUp, d, level_pay(lost));

  damage_boss(d, payout.damage);                    // features/boss.cpp
  if (payout.xp != 0) advance_season(d, payout.xp); // features/seasons.cpp: the track fills from all XP
  return payout;
}

// The on-time bonus of a dose, a task or a weigh-in: + kOnTimeXpPercent of that source's XP.
Payout Game::on_time_bonus(Source source) const {
  return Payout{rule(source).pay.xp * balance::kOnTimeXpPercent / 100, 0, 0, 0};
}

} // namespace pet
