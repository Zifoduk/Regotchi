// Rewards: XP, levels, coins and the weekly boss.
// Every good habit calls give_reward() with one of the balance::kReward... values:
// XP fills the level bar, coins are kept, and "damage" hurts this week's boss.
// Undoing an action calls take_back_reward() with the same value.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

const char* boss_name(int week) {
  static const char* const kNames[] = {"Couch Goblin", "Snack Slime", "Sofa Dragon", "Snooze Ghost"};
  int index = ((week % 4) + 4) % 4; // 0..3, also for negative weeks
  return kNames[index];
}

// Level n -> n+1 costs 100 * n XP.
int Game::xp_for_next_level() const {
  return balance::kXpPerLevelStep * state.level;
}

void Game::give_reward(int d, balance::Reward reward) {
  DayLog& day_log = edit_day(d);
  state.xp = std::max(0, state.xp + reward.xp);
  state.coins = std::max(0, state.coins + reward.coins);
  day_log.coins = std::max(0, day_log.coins + reward.coins);

  damage_boss(d, reward.damage);

  // Level up as many times as the XP allows, with bonus coins each time.
  while (state.xp >= xp_for_next_level()) {
    state.xp -= xp_for_next_level();
    state.level++;
    int bonus = balance::kCoinsPerLevel * state.level;
    state.coins += bonus;
    day_log.coins += bonus;
    emit(EventType::LevelUp, state.level);
    announce_unlocks(state.level); // features/room.cpp
  }
  needs_save = true;
}

void Game::take_back_reward(int d, balance::Reward reward) {
  give_reward(d, {-reward.xp, -reward.coins, -reward.damage});
}

// Positive damage hurts the boss; negative (from an undo) heals it again.
void Game::damage_boss(int d, int damage) {
  update_weekly_boss(d);
  Boss& boss = state.boss;
  if (boss.hp == 0) return; // already beaten this week
  if (damage > 0) {
    boss.hp = std::max(0, boss.hp - damage);
    emit(EventType::BossHit, damage);
    if (boss.hp == 0) {
      boss.defeated++;
      emit(EventType::BossDefeated, boss.week, boss_name(boss.week));
      drop_boss_loot(boss.week); // features/room.cpp
      give_reward(d, balance::kRewardBoss);
    }
  } else if (damage < 0) {
    boss.hp = std::min(boss.max_hp, boss.hp - damage);
  }
}

// A new week (Monday to Sunday) brings a new boss at full health.
void Game::update_weekly_boss(int d) {
  int week = week_of_day(d);
  if (state.boss.week == week) return;
  state.boss.week = week;
  state.boss.max_hp = balance::kBossHp;
  state.boss.hp = balance::kBossHp;
  emit(EventType::NewBoss, week, boss_name(week));
}

} // namespace pet
