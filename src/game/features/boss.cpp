// The weekly boss (Overhaul_plan.md, section 4.1): every reward's damage (balance::kSources) hurts it, and an undo
// heals it again until it is beaten. A new one comes each Monday.
//
//  - It adapts: its HP is kBossHpPercent of the median damage your habits did in each of the last 3 weeks (all of
//    it, also after that week's boss was beaten), never below kBossMinHp. So it takes about 5 good days at your own
//    pace, for a light player as much as a busy one.
//  - Tiers: each boss beaten raises the tier (more HP, a star more for each tier above 1, and legendary loot from
//    kBossLegendaryTier); one that gets away lowers it.
//  - A day with fewer than kBossHealGoals daily goals heals it kBossHealPercent of its HP (not while you are away).
//  - Eight bosses take turns, so the same one comes back every two months.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

namespace {

struct BossKind {
  const char* name;
  const char* look; // its pictures: boss_<look>, boss_<look>_hurt, boss_<look>_beaten (the blob until drawn)
};
const BossKind kBosses[] = {
    {"Couch Goblin", "goblin"},    {"Snack Slime", "slime"},   {"Sofa Dragon", "dragon"},     {"Snooze Ghost", "ghost"},
    {"Remote Gremlin", "gremlin"}, {"Crumb Kraken", "kraken"}, {"Doom Scroller", "scroller"}, {"Blanket Yeti", "yeti"},
};
constexpr int kBossCount = (int)(sizeof(kBosses) / sizeof(kBosses[0]));

int boss_index(int week) {
  return ((week % kBossCount) + kBossCount) % kBossCount; // also for negative weeks
}

} // namespace

// A season's last week has the season's own boss (features/seasons.cpp).
const char* boss_name(int week) {
  if (const char* seasonal = season_boss_name(week)) return seasonal;
  return kBosses[boss_index(week)].name;
}

const char* boss_look(int week) {
  if (const char* seasonal = season_boss_look(week)) return seasonal;
  return kBosses[boss_index(week)].look;
}

// What beating this week's boss pays: kRewardBoss, and a star more for each tier above 1.
Payout Game::boss_reward() const {
  Payout reward = balance::kRewardBoss;
  reward.stars += (state.boss.tier - 1) * balance::kBossStarsPerTier;
  return reward;
}

// Positive damage hurts the boss; negative (from an undo) heals it again. Damage on a day of a week that is over
// changes nothing: that boss has gone.
void Game::damage_boss(int d, int damage) {
  update_weekly_boss(d);
  Boss& boss = state.boss;
  if (week_of_day(d) != boss.week || damage == 0) return;
  boss.damage = std::max(0, boss.damage + damage); // sets the HP of the bosses to come
  if (boss.hp == 0) return;                        // already beaten this week
  if (damage > 0) {
    boss.hp = std::max(0, boss.hp - damage);
    emit(EventType::BossHit, damage);
    if (boss.hp == 0) {
      boss.defeated++;
      emit(EventType::BossDefeated, boss.week, boss_name(boss.week));
      drop_boss_loot(boss.week, boss.tier); // features/catalog.cpp
      earn(Source::Boss, d, boss_reward());
    }
  } else {
    boss.hp = std::min(boss.max_hp, boss.hp - damage);
  }
}

// The HP a new boss gets: from the median of the past weeks' damage, and the tier.
int Game::boss_hp() const {
  const Boss& boss = state.boss;
  std::vector<int> weeks;
  for (int damage : boss.past_damage)
    if (damage >= 0) weeks.push_back(damage);
  std::sort(weeks.begin(), weeks.end());
  int median = 0;
  if (weeks.size() % 2 == 1)
    median = weeks[weeks.size() / 2];
  else if (!weeks.empty())
    median = (weeks[weeks.size() / 2 - 1] + weeks[weeks.size() / 2]) / 2;
  int hp = std::max(balance::kBossMinHp, median * balance::kBossHpPercent / 100);
  return hp * (100 + (boss.tier - 1) * balance::kBossTierPercent) / 100;
}

// A new week (Monday to Sunday) brings a new boss at full health. The last one's week goes into the past weeks
// (and a week with no boss counts as no damage), and its tier goes up if it was beaten, down if it got away.
void Game::update_weekly_boss(int d) {
  int week = week_of_day(d);
  Boss& boss = state.boss;
  if (boss.week >= week) return; // this week's, or a day of a week that is over (an undo)
  if (boss.week >= 0) {
    int weeks_since = std::min(week - boss.week, balance::kBossWeeksAveraged);
    for (int w = 0; w < weeks_since; w++) {
      std::copy_backward(boss.past_damage, boss.past_damage + balance::kBossWeeksAveraged - 1,
                         boss.past_damage + balance::kBossWeeksAveraged);
      boss.past_damage[0] = w == 0 ? boss.damage : 0;
    }
    boss.tier = boss.hp == 0 ? std::min(balance::kBossMaxTier, boss.tier + 1) : std::max(1, boss.tier - 1);
  }
  boss.week = week;
  boss.damage = 0;
  boss.max_hp = boss_hp();
  boss.hp = boss.max_hp;
  emit(EventType::NewBoss, week, boss_name(week));
}

// When a day ends: fewer than kBossHealGoals daily goals heals this week's boss a little (once a day).
void Game::heal_boss(int d) {
  Boss& boss = state.boss;
  if (boss.week != week_of_day(d) || boss.hp == 0 || away(d)) return;
  if (daily_goals_met(d) >= balance::kBossHealGoals) return;
  int heal = std::max(1, boss.max_hp * balance::kBossHealPercent / 100);
  boss.hp = std::min(boss.max_hp, boss.hp + heal);
  emit(EventType::BossHealed, heal, boss_name(boss.week));
}

} // namespace pet
