// The economy's types (Documentation/Economy/Overhaul_plan.md, section 9).
//
// Every way to earn is a Source, with one line in balance::kSources: what it pays each time and how many times a
// day it pays. A feature says what happened with Game::earn(Source::Task, day), and Game::unearn() when it is undone;
// the economy (features/economy.cpp) applies the daily cap, pays into the Wallet, hurts the boss, counts it on the
// day (DayLog::earned) and emits one EventType::Earned. Nothing else changes the wallet, except spending.
#pragma once
#include <cstdint>

namespace pet {

// Saved by key (SourceRule::key), never by number: add new ones anywhere before Count.
enum class Source : uint8_t {
  Glass,           // a glass of water, up to the goal
  BonusGlass,      // a glass past the goal
  Vitamin,         // a dose taken
  Task,            // a task done
  WeighIn,         // the day's weigh-in
  WeightMilestone, // each whole kg lost
  Activity,        // a timed activity, by its minutes (activity.cpp works the amount out)
  Checkpoint,      // an exercise trip's checkpoint
  Treasure,        // an exercise trip's treasure
  ExtraMile,       // an exercise trip's extra mile
  PersonalBest,    // the longest session yet of an activity type
  FocusRound,      // a focus round run to the end
  FocusTask,       // a session task ticked off in a focus round
  FocusSkip,       // a focus round skipped (a penalty)
  Quest,           // a daily quest done
  PerfectDay,      // all four daily goals met
  PlanWeek,        // a weight-plan week ending on target
  Boss,            // the weekly boss beaten
  LevelUp,         // a new level (every kStarEveryLevels-th pays a star)
  HardQuest,       // the hard one of the day's quests
  Challenge,       // the weekly challenge done
  ClearList,       // every task of the day done
  OnTime,          // a dose, a task or a weigh-in on time
  StreakChest,     // the daily streak chest
  StreakMilestone, // the overall streak reaching 7, 14, 30... days
  Trophy,          // a trophy won (features/trophies.cpp)
  SeasonTier,      // a tier of the season track (features/seasons.cpp)
  WaterCombo,      // kWaterComboLength water reminders in a row answered in time (features/water.cpp)
  Count
};
constexpr int kSourceCount = (int)Source::Count;

// What something pays. Also what balance.hpp calls a Reward.
struct Payout {
  int xp = 0, coins = 0, damage = 0; // damage: to this week's boss
  int stars = 0;                     // the scarce currency, for big wins only

  constexpr Payout operator*(int times) const { return {xp * times, coins * times, damage * times, stars * times}; }
  constexpr Payout operator-() const { return {-xp, -coins, -damage, -stars}; }
  constexpr Payout& operator+=(const Payout& more) {
    xp += more.xp, coins += more.coins, damage += more.damage, stars += more.stars;
    return *this;
  }
  constexpr bool empty() const { return xp == 0 && coins == 0 && damage == 0 && stars == 0; }
  constexpr bool operator==(const Payout& other) const {
    return xp == other.xp && coins == other.coins && damage == other.damage && stars == other.stars;
  }
};

// One line of balance::kSources.
struct SourceRule {
  Source source;
  const char* key;  // its name in the save ("glass"): never change one
  Payout pay;       // each time it pays; empty for a source whose amount the feature works out
  int daily_cap;    // times a day it pays (past it, it still counts for goals and quests); 0 = no cap here
  bool soft_capped; // a habit: its coins count towards kSoftCapCoins a day, and past it pay half
};

// Coins, stars and all the XP ever earned. The level comes from the XP (level_for_xp), so an undo that takes XP
// back takes the level back too.
struct Wallet {
  int coins = 0; // below 0 after an undo of coins already spent: the shop waits until they are earned back
  int stars = 0;
  int xp_total = 0;
};

int level_for_xp(int xp_total); // level n -> n+1 costs balance::kXpPerLevelStep * n
int xp_to_reach(int level);     // the total XP at which a level starts (level 1: 0)

// The day's counts for each source, kept in DayLog: how many times it happened, and the coins it paid.
struct DayEarnings {
  uint16_t times[kSourceCount] = {};
  int16_t coins[kSourceCount] = {};
};

// ============================================================ Spending: prices and gates

// What a catalogue entry costs. Both empty = never sold (gifts, loot, founders).
struct Price {
  int coins = 0, stars = 0;
  constexpr bool sold() const { return coins > 0 || stars > 0; }
};

// What using a consumable does (features/pantry.cpp). A day's special meal and boost are saved as these numbers:
// add new ones at the end.
enum class Effect : uint8_t {
  None,
  Kibble,     // the day's meal
  FishDinner, // a special meal: + mood
  Feast,      // a special meal: + mood and + boss damage
  Catnip,     // + bond
  Sardine,    // + mood
  Yarn,       // + bond
  FocusTea,   // a boost: + XP from focus sessions
  BossBait,   // a boost: + boss damage
  LuckyCharm, // a boost: + gift chance
};

// The cat's age. Also a gate: some things wait until the cat is grown up.
enum class LifeStage { Kitten, Young, Adult, Elder };

// The cat's personality, from your habits of the last month (features/traits.cpp). Also a gate.
enum class Trait { None, Athletic, Tidy, Studious, Splashy };

// What it takes to unlock something: all of it is needed (Overhaul_plan.md, section 6.1). The catalogue's gates are
// in balance::kCatalogRules; Game::check() (features/unlocks.cpp) says what is still missing.
struct Requirement {
  int level = 0;
  int bond_level = 0;
  int best_streak = 0; // the best overall streak, in days
  int bosses = 0;      // weekly bosses beaten
  LifeStage stage = LifeStage::Kitten;
  int trophies = 0;          // trophies won
  int treasures = 0;         // expedition treasures found
  Trait trait = Trait::None; // the personality the cat must have now
};

// The first thing a Requirement still needs: Gate::None when it is met. Numbers, not words: the UI writes "Lv 12".
enum class Gate { None, Level, Bond, Streak, Bosses, Stage, Trophies, Base, Treasures, Trait, Season };
struct Missing {
  Gate gate = Gate::None;
  int need = 0; // the level, bond level, streak days, bosses, LifeStage or Trait as a number, the base entry...
  constexpr bool met() const { return gate == Gate::None; }
};

} // namespace pet
