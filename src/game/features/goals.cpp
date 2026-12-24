// Daily goals, quests, Perfect Day and streaks.
//
//  - Four daily goals: water, vitamins, activity and tasks.
//  - Three daily quests, picked fresh each day (the same three all day): an easy one, a medium one and a hard one,
//    which pays a star (kRewardHardQuest).
//  - Perfect Day: all four goals met (kRewardPerfectDay, with a star).
//  - Clear the list: every task of the day done, with at least kClearListMinTasks (kRewardClearList, once a day).
//  - The weekly challenge (features/challenge.cpp) is checked with them.
//  - An undo checks the quests and Perfect Day again: one that no longer holds gives its reward back, and doing it
//    again earns it again.
//  - Presents: the gifts a day's quests and Perfect Day find are wrapped when the day ends, and wait in the morning.
//  - Streaks: worked out when a day ends. The overall streak needs 3 of the 4 goals,
//    and a streak freeze (earned every 7 days, or bought) saves it once. A lost one can be repaired the next day
//    (features/shop_extras.cpp). While you are away the streaks wait. A day that keeps the streak going opens the
//    streak chest (kChestCoins, and a treat every 7th day), and the streak reaching 7, 14, 30... days pays stars.
//  - Daily ceremonies: the morning card, the evening wrap-up and the Sunday report card
//    (shown by the UI; the rules for when, and what they count, are here).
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
  // The hard ones
  kDosesOnTime,
  kWaterBy17,
  kTwoActivities,
  kClearFourTasks,
  kMove60,
  // Not in any day's order: the easy quest of a day you come back to (features/welcome_back.cpp)
  kWelcomeBack,
  kQuestKindCount,
};

const char* const kQuestText[kQuestKindCount] = {
    "Drink 2 glasses before noon",  "Hit your water goal",
    "Take vitamins before 10:00",   "Log an activity",
    "Move for 45 minutes",          "Finish 2 tasks",
    "Pet the cat 3 times",          "Log your weight",
    "Every dose within 15 minutes", "Hit your water goal by 17:00",
    "Two activities today",         "Clear a list of 4 or more tasks",
    "Move for 60 minutes",          "Welcome back! Pet the cat",
};

// Each slot of the day has its own level: easy, medium, hard.
const int kQuestTier[kQuestKindCount] = {0, 1, 1, 0, 1, 1, 0, 0, 2, 2, 2, 2, 2, -1}; // -1: picked another way

const int kQuestsPerDay = kQuestSlots;

// The tasks on day d's list (for it, or done on it), or 0 if one of them is still open.
int cleared_list(const State& state, int d) {
  int listed = 0;
  for (const Task& task : state.tasks) {
    if (task.day == d && task.done_day == -1) return 0;
    if (task.day == d || task.done_day == d) listed++;
  }
  return listed;
}

// The tasks goal: every task for the day is done, and there was at least one (an empty list doesn't count).
bool all_tasks_done(const State& state, int d) {
  return cleared_list(state, d) > 0;
}

bool all_vitamins_taken(const State& state, const DayLog& log) {
  for (int i = 0; i < (int)state.vitamins.size(); i++)
    if (!log.took_vitamin(i)) return false;
  return true;
}

} // namespace

// ------------------------------------------------------------ daily goals

int Game::daily_goals_met(int d) const {
  return day_summary(d).goals_met;
}

bool Game::is_perfect_day(int d) const {
  return daily_goals_met(d) == 4;
}

// ------------------------------------------------------------ quests

// Every quest kind of a level (0 easy, 1 medium, 2 hard) in the day's order. They look random but are worked out
// from the day number, so they stay the same all day (and need no saving): the first is the day's quest of that
// level, the rest what a reroll brings.
std::vector<int> Game::quest_order(int d, int tier) const {
  std::vector<int> pool;
  for (int kind = 0; kind < kQuestKindCount; kind++) {
    if (kQuestTier[kind] != tier) continue;
    bool needs_vitamins = kind == kVitaminsEarly || kind == kDosesOnTime;
    if (needs_vitamins && state.vitamins.empty()) continue; // impossible without vitamins
    pool.push_back(kind);
  }
  uint32_t seed = (uint32_t)d * 2654435761u + 12345u + (uint32_t)tier * 7919u;
  std::vector<int> order;
  while (!pool.empty()) {
    seed = seed * 1664525u + 1013904223u; // a simple pseudo-random number generator
    size_t i = (seed >> 16) % pool.size();
    order.push_back(pool[i]);
    pool.erase(pool.begin() + (long)i);
  }
  return order;
}

// Today's three quests: the day's own, with any swapped by a reroll (features/shop_extras.cpp).
std::vector<int> Game::quest_kinds(int d) const {
  if (away(d)) return {}; // quests pause while you are away (features/away.cpp)
  std::vector<int> picked;
  for (int tier = 0; tier < kQuestsPerDay; tier++) picked.push_back(quest_order(d, tier)[0]);
  if (welcome_back(d)) picked[0] = kWelcomeBack; // back after days away: an easy hello instead
  const DayLog& log = day(d);
  for (int slot = 0; slot < (int)picked.size() && slot < kQuestSlots; slot++)
    if (log.quest_swap[slot] >= 0 && log.quest_swap[slot] < kQuestKindCount) picked[slot] = log.quest_swap[slot];
  return picked;
}

bool Game::quest_kind_done(int kind, int d) const {
  return quest_is_done(kind, d);
}

const char* quest_text(int kind) {
  return kind >= 0 && kind < kQuestKindCount ? kQuestText[kind] : "";
}

int quest_tier(int kind) {
  return kind >= 0 && kind < kQuestKindCount ? std::max(0, kQuestTier[kind]) : 0;
}

// What the quest in a slot pays: the last slot is the hard one.
static Source quest_source(int slot) {
  return slot == kQuestSlots - 1 ? Source::HardQuest : Source::Quest;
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
  case kWaterGoal:
    return log.glasses() >= state.water_goal;
  case kVitaminsEarly: {
    if (state.vitamins.empty()) return false;
    for (int i = 0; i < (int)state.vitamins.size(); i++)
      if (!log.took_vitamin(i) || log.vit_minutes[i] >= 10 * 60) return false;
    return true;
  }
  case kAnyActivity:
    return log.activities >= 1;
  case kMove45:
    return log.active_minutes >= 45;
  case kTwoTasks:
    return log.tasks_done >= 2;
  case kPetThreeTimes:
    return log.pets >= 3;
  case kWeighIn:
    return log.weighed;
  case kDosesOnTime:
    return doses_on_time(d, balance::kHardQuestDoseMin);
  case kWaterBy17:
    return std::count_if(log.glass_minutes.begin(), log.glass_minutes.end(),
                         [](int minute) { return minute < balance::kHardQuestWaterByMin; }) >= state.water_goal;
  case kTwoActivities:
    return log.activities >= 2;
  case kClearFourTasks:
    return cleared_list(state, d) >= balance::kHardQuestClearTasks;
  case kMove60:
    return log.active_minutes >= balance::kHardQuestMoveMinutes;
  case kWelcomeBack:
    return log.pets >= 1;
  }
  return false;
}

std::vector<Quest> Game::quests(Time now) const {
  int d = day_of(now);
  const DayLog& log = day(d);
  std::vector<int> kinds = quest_kinds(d);
  std::vector<Quest> list;
  for (int slot = 0; slot < (int)kinds.size(); slot++)
    list.push_back({kinds[slot], kQuestText[kinds[slot]], bit_is_set(log.quests_done, slot), slot});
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
    if (bit_is_set(today.quests_done, slot)) continue; // already rewarded
    if (!quest_is_done(kinds[slot], d)) continue;
    set_bit(today.quests_done, slot);
    earn(quest_source(slot), d);
    emit(EventType::QuestDone, slot, kQuestText[kinds[slot]]);
  }

  if (today.earned.times[(int)Source::ClearList] == 0 && cleared_list(state, d) >= balance::kClearListMinTasks) {
    earn(Source::ClearList, d);
    emit(EventType::ListCleared, cleared_list(state, d));
  }
  check_challenge(d); // features/challenge.cpp
  check_trophies(d);  // features/trophies.cpp

  if (!today.perfect && is_perfect_day(d)) {
    today.perfect = true;
    today.perfect_coins = earn(Source::PerfectDay, d).coins;
    emit(EventType::PerfectDay, today.perfect_coins);
  }
  update_body_stage(now);
}

// After an undo on day d: a quest or Perfect Day that no longer holds gives its reward back.
void Game::recheck_goals(int d) {
  DayLog& log = edit_day(d);
  std::vector<int> kinds = quest_kinds(d);
  for (int slot = 0; slot < (int)kinds.size(); slot++) {
    if (!bit_is_set(log.quests_done, slot) || quest_is_done(kinds[slot], d)) continue;
    log.quests_done &= ~(1u << slot);
    unearn(quest_source(slot), d);
  }
  if (log.earned.times[(int)Source::ClearList] > 0 && cleared_list(state, d) < balance::kClearListMinTasks)
    unearn(Source::ClearList, d);
  recheck_challenge(d); // features/challenge.cpp
  recheck_trophies(d);  // features/trophies.cpp
  if (log.perfect && !is_perfect_day(d)) {
    log.perfect = false;
    unearn(Source::PerfectDay, d);
    log.perfect_coins = 0;
  }
}

// ------------------------------------------------------------ when a day ends

void Game::close_day(int d) {
  DayLog& log = edit_day(d);
  if (log.goals_closed) return;
  log.goals_closed = true;

  // Presents come in the morning: what the day's quests and Perfect Day found is waiting at the next wake (the day
  // is over, so nothing can undo them now). features/catalog.cpp
  std::vector<int> kinds = quest_kinds(d);
  for (int slot = 0; slot < (int)kinds.size(); slot++)
    if (bit_is_set(log.quests_done, slot))
      find_gift(d, (uint32_t)d * kQuestsPerDay + (uint32_t)slot, balance::kGiftChancePercent);
  if (log.perfect) find_gift(d, (uint32_t)d, 100); // a Perfect Day always brings one, unless a quest's did
  heal_boss(d);                                    // a poor day heals the boss (features/boss.cpp)
  // A cat that trusts you brings a present every Sunday night, on top of the day's gifts (features/catalog.cpp).
  if (weekday_of_day(d) == 6 && bond_level() >= balance::kBondPresentLevel && !away(d) && anything_to_find()) {
    state.room.gifts_waiting++;
    emit(EventType::GiftFound, state.room.gifts_waiting);
  }

  // Away: the streaks wait (features/away.cpp).
  Streaks& streaks = state.streaks;
  if (away(d)) {
    reward_plan_week(d);
    check_trophies(d);
    return;
  }

  // Each goal's own streak: one more day, or back to zero.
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
    open_streak_chest(d);
    constexpr int kMilestones = (int)(sizeof(balance::kStreakMilestoneDays) / sizeof(int));
    for (int i = 0; i < kMilestones; i++) {
      if (streaks.overall != balance::kStreakMilestoneDays[i]) continue;
      earn(Source::StreakMilestone, d, Payout{0, 0, 0, balance::kStreakMilestoneStars[i]});
      emit(EventType::StreakMilestone, streaks.overall, std::to_string(balance::kStreakMilestoneStars[i]));
    }
  } else if (streaks.overall > 0 && streaks.freezes > 0) {
    streaks.freezes--; // a missed day, but a freeze keeps the streak alive
    emit(EventType::StreakFreezeUsed, streaks.overall);
  } else {
    // Lost: it can be bought back with stars the next day (features/shop_extras.cpp).
    if (streaks.overall >= balance::kRepairMinStreak) {
      streaks.lost = streaks.overall;
      streaks.lost_day = d + 1;
    }
    streaks.overall = 0;
  }

  reward_plan_week(d); // features/weight_plan.cpp
  check_trophies(d);   // the streak trophies (features/trophies.cpp)
}

// The coins in the chest of a streak's n-th day.
int streak_chest_coins(int streak) {
  constexpr int n = (int)(sizeof(balance::kChestCoins) / sizeof(balance::kChestCoins[0]));
  return streak > 0 ? balance::kChestCoins[(streak - 1) % n] : 0;
}

// The streak chest of a day that kept the overall streak going (the day is over, so it is never undone). Every 7th
// day it also holds a treat, while there is room in the pantry for one.
void Game::open_streak_chest(int d) {
  int streak = state.streaks.overall;
  int coins = streak_chest_coins(streak);
  earn(Source::StreakChest, d, Payout{0, coins, 0, 0});
  std::string treat;
  constexpr int kWeek = (int)(sizeof(balance::kChestCoins) / sizeof(balance::kChestCoins[0]));
  if (streak % kWeek == 0) {
    static const char* const kTreats[] = {"treat_catnip", "treat_sardine", "treat_yarn"};
    int item = find_catalog_entry(kTreats[(streak / kWeek) % 3]);
    if (item >= 0 && owned_count(item) < kCatalog[item].stack) {
      give_item(item);
      treat = kCatalog[item].name;
    }
  }
  emit(EventType::StreakChest, coins, treat);
}

// What tonight's chest will hold if today keeps the streak going (the evening wrap-up shows it); 0 if it won't.
int Game::streak_chest_tonight(Time now) const {
  int d = day_of(now);
  if (away(d) || daily_goals_met(d) < balance::kGoalsForStreakDay) return 0;
  return streak_chest_coins(state.streaks.overall + 1);
}

// ------------------------------------------------------------ daily ceremonies

// The morning card from kMorningCardStartMin, then the evening wrap-up from kWrapUpStartMin until the game day
// ends (04:00). On Sundays the week's report card takes the wrap-up's place. Nothing from 04:00 until morning.
Ceremony Game::ceremony(Time now) const {
  int minute = day_minute(now);
  if (minute < balance::kMorningCardStartMin) return Ceremony::None;
  if (minute < balance::kWrapUpStartMin) return Ceremony::Morning;
  bool sunday = weekday_of_day(day_of(now)) == balance::kReportCardWeekday;
  return sunday ? Ceremony::Report : Ceremony::Evening;
}

bool Game::recap_time(Time now) const {
  Ceremony now_showing = ceremony(now);
  return now_showing == Ceremony::Evening || now_showing == Ceremony::Report;
}

DaySummary Game::day_summary(int d) const {
  const DayLog& log = day(d);
  DaySummary summary;
  summary.water = log.glasses() >= state.water_goal;
  summary.vitamins = all_vitamins_taken(state, log);
  summary.activity = log.active_minutes >= state.activity_goal;
  summary.tasks = all_tasks_done(state, d);
  summary.goals_met = (int)summary.water + (int)summary.vitamins + (int)summary.activity + (int)summary.tasks;
  summary.quests = (int)quest_kinds(d).size();
  for (int slot = 0; slot < summary.quests; slot++)
    if (bit_is_set(log.quests_done, slot)) summary.quests_done++;
  summary.coins = log.coins;
  summary.perfect = log.perfect;
  summary.streak_day = summary.goals_met >= balance::kGoalsForStreakDay;
  return summary;
}

WeekReport Game::week_report(int d) const {
  WeekReport report;
  int monday = d - weekday_of_day(d);
  int first = std::max(monday, day_of(state.adopted_at)); // days before the cat arrived don't count
  for (int each = first; each <= d; each++) {
    DaySummary summary = day_summary(each);
    report.days++;
    report.goals_met += summary.goals_met;
    report.goals_possible += 4;
    if (summary.perfect) report.perfect_days++;
    report.coins += summary.coins;
  }
  int percent = report.goals_possible ? 100 * report.goals_met / report.goals_possible : 0;
  if (percent >= balance::kGradeAPercent)
    report.grade = 'A';
  else if (percent >= balance::kGradeBPercent)
    report.grade = 'B';
  else if (percent >= balance::kGradeCPercent)
    report.grade = 'C';

  int week = week_of_day(d);
  report.boss = boss_name(week);
  if (state.boss.week == week) {
    report.boss_defeated = state.boss.hp == 0;
    report.boss_hp = state.boss.hp;
    report.boss_max_hp = state.boss.max_hp;
  }
  return report;
}

} // namespace pet
