// Daily goals, quests, Perfect Day and streaks.
//
//  - Four daily goals: water, vitamins, activity and tasks.
//  - Three daily quests, picked fresh each day (the same three all day).
//  - Perfect Day: all four goals met. It doubles the day's coins.
//  - Streaks: worked out when a day ends. The overall streak needs 3 of the 4 goals,
//    and a streak freeze (earned every 7 days) saves it once.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

namespace {

enum QuestKind {
  kWaterBeforeNoon,
  kWaterGoal,
  kVitaminsEarly,
  kAnyActivity,
  kMove45,
  kTwoTasks,
  kPetThreeTimes,
  kWeighIn,
  kQuestKindCount,
};

const char* const kQuestText[kQuestKindCount] = {
    "Drink 2 glasses before noon", "Hit your water goal",  "Take vitamins before 10:00",
    "Log an activity",             "Move for 45 minutes",  "Finish 2 tasks",
    "Pet the cat 3 times",         "Log your weight",
};

const int kQuestsPerDay = 3;

bool all_tasks_done(const State& state, int d) {
  for (const Task& task : state.tasks)
    if (task.day == d && task.done_day == -1) return false;
  return true;
}

bool all_vitamins_taken(const State& state, const DayLog& log) {
  for (int i = 0; i < (int)state.vitamins.size(); i++)
    if (!log.took_vitamin(i)) return false;
  return true;
}

}  // namespace

// ------------------------------------------------------------ daily goals

int Game::daily_goals_met(int d) const {
  const DayLog& log = day(d);
  int met = 0;
  if (log.glasses() >= state.water_goal) met++;
  if (all_vitamins_taken(state, log)) met++;
  if (log.active_minutes >= state.activity_goal) met++;
  if (all_tasks_done(state, d)) met++;
  return met;
}

bool Game::is_perfect_day(int d) const { return daily_goals_met(d) == 4; }

// ------------------------------------------------------------ quests

// Today's three quests. They look random but are worked out from the day number,
// so they stay the same all day (and need no saving).
std::vector<int> Game::quest_kinds(int d) const {
  std::vector<int> pool;
  for (int kind = 0; kind < kQuestKindCount; kind++) {
    if (kind == kVitaminsEarly && state.vitamins.empty()) continue;  // impossible without vitamins
    pool.push_back(kind);
  }
  uint32_t seed = (uint32_t)d * 2654435761u + 12345u;
  std::vector<int> picked;
  while ((int)picked.size() < kQuestsPerDay && !pool.empty()) {
    seed = seed * 1664525u + 1013904223u;  // a simple pseudo-random number generator
    size_t i = (seed >> 16) % pool.size();
    picked.push_back(pool[i]);
    pool.erase(pool.begin() + (long)i);
  }
  return picked;
}

bool Game::quest_is_done(int kind, int d) const {
  const DayLog& log = day(d);
  switch (kind) {
    case kWaterBeforeNoon: {
      int before_noon = 0;
      for (int minute : log.glass_minutes)
        if (minute < 12 * 60) before_noon++;
      return before_noon >= 2;
    }
    case kWaterGoal: return log.glasses() >= state.water_goal;
    case kVitaminsEarly: {
      if (state.vitamins.empty()) return false;
      for (int i = 0; i < (int)state.vitamins.size(); i++)
        if (!log.took_vitamin(i) || log.vit_minutes[i] >= 10 * 60) return false;
      return true;
    }
    case kAnyActivity: return log.activities >= 1;
    case kMove45: return log.active_minutes >= 45;
    case kTwoTasks: return log.tasks_done >= 2;
    case kPetThreeTimes: return log.pets >= 3;
    case kWeighIn: return log.weighed;
  }
  return false;
}

std::vector<Quest> Game::quests(Time now) const {
  int d = day_of(now);
  const DayLog& log = day(d);
  std::vector<int> kinds = quest_kinds(d);
  std::vector<Quest> list;
  for (int slot = 0; slot < (int)kinds.size(); slot++)
    list.push_back({kinds[slot], kQuestText[kinds[slot]], bit_is_set(log.quests_done, slot)});
  return list;
}

// ------------------------------------------------------------ after every action

// Called after every action: today's check-in, quests, Perfect Day and body shape.
void Game::check_goals(Time now) {
  int d = day_of(now);
  DayLog& today = edit_day(d);
  if (!today.checked_in) {
    today.checked_in = true;
    state.bond += balance::kBondPerCheckIn;
  }

  std::vector<int> kinds = quest_kinds(d);
  for (int slot = 0; slot < (int)kinds.size(); slot++) {
    if (bit_is_set(today.quests_done, slot)) continue;  // already rewarded
    if (!quest_is_done(kinds[slot], d)) continue;
    set_bit(today.quests_done, slot);
    give_reward(d, balance::kRewardQuest);
    emit(EventType::QuestDone, slot, kQuestText[kinds[slot]]);
  }

  if (!today.perfect && is_perfect_day(d)) {
    today.perfect = true;
    int bonus = today.coins;  // Perfect Day doubles the day's coins
    give_reward(d, {balance::kRewardPerfectDay.xp, bonus, balance::kRewardPerfectDay.damage});
    emit(EventType::PerfectDay, bonus);
  }
  update_body_stage(now);
}

// ------------------------------------------------------------ when a day ends

void Game::close_day(int d) {
  DayLog& log = edit_day(d);
  if (log.goals_closed) return;
  log.goals_closed = true;

  // Each goal's own streak: one more day, or back to zero.
  Streaks& streaks = state.streaks;
  streaks.water = log.glasses() >= state.water_goal ? streaks.water + 1 : 0;
  streaks.vitamins = all_vitamins_taken(state, log) ? streaks.vitamins + 1 : 0;
  streaks.activity = log.active_minutes >= state.activity_goal ? streaks.activity + 1 : 0;
  streaks.tasks = all_tasks_done(state, d) ? streaks.tasks + 1 : 0;

  // The overall streak, with streak freezes.
  if (daily_goals_met(d) >= balance::kGoalsForStreakDay) {
    streaks.overall++;
    streaks.best_overall = std::max(streaks.best_overall, streaks.overall);
    bool earned_freeze = streaks.overall % balance::kFreezeEveryDays == 0;
    if (earned_freeze && streaks.freezes < balance::kMaxFreezes) {
      streaks.freezes++;
      emit(EventType::StreakFreezeEarned, streaks.freezes);
    }
  } else if (streaks.overall > 0 && streaks.freezes > 0) {
    streaks.freezes--;  // a missed day, but a freeze keeps the streak alive
    emit(EventType::StreakFreezeUsed, streaks.overall);
  } else {
    streaks.overall = 0;
  }

  reward_plan_week(d);  // features/weight_plan.cpp
}

}  // namespace pet
