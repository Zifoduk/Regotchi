// The weekly challenge (Overhaul_plan.md, section 4.2): one harder goal a week, Monday to Sunday, counted from the
// week's days. Done, it pays kRewardChallenge (with 2 stars) once; an undo that makes it no longer hold takes that
// back while the week lasts. It can be swapped once a week for coins (with an Undo straight after).
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "game/game.hpp"

namespace pet {

namespace {

enum ChallengeKind {
  kActiveMinutes,
  kGlassesBeforeNoon,
  kDosesOnTime,
  kFocusRounds,
  kPerfectDays,
  kTasks,
  kWaterDays,
  kActivities,
  kChallengeKindCount,
};

struct ChallengeInfo {
  const char* text;
  int goal;
};
const ChallengeInfo kChallenges[kChallengeKindCount] = {
    {"Move for %d minutes", balance::kChallengeActiveMinutes},
    {"Drink %d glasses before noon", balance::kChallengeGlassesBeforeNoon},
    {"%d days with every dose on time", balance::kChallengeDaysDosesOnTime},
    {"Finish %d focus rounds", balance::kChallengeFocusRounds},
    {"Have %d Perfect Days", balance::kChallengePerfectDays},
    {"Finish %d tasks", balance::kChallengeTasks},
    {"Hit your water goal on %d days", balance::kChallengeWaterDays},
    {"Log %d activities", balance::kChallengeActivities},
};

int monday_of_week(int week) {
  return week * 7 - 3; // week_of_day() counts from a Monday
}

} // namespace

// Every dose taken within kOnTimeDoseMin of its time (and there is at least one).
bool Game::doses_on_time(int d, int window) const {
  const DayLog& log = day(d);
  if (state.vitamins.empty()) return false;
  for (int i = 0; i < (int)state.vitamins.size(); i++)
    if (!log.took_vitamin(i) || std::abs(log.vit_minutes[i] - state.vitamins[i].minute) > window) return false;
  return true;
}

// The week's challenges in order: the first is the week's, the second what a swap brings. They look random but come
// from the week number, so they need no saving.
std::vector<int> Game::challenge_order(int week) const {
  std::vector<int> pool;
  for (int kind = 0; kind < kChallengeKindCount; kind++)
    if (kind != kDosesOnTime || !state.vitamins.empty()) pool.push_back(kind);
  uint32_t seed = (uint32_t)week * 2246822519u + 977u;
  std::vector<int> order;
  while (!pool.empty()) {
    seed = seed * 1664525u + 1013904223u;
    size_t i = (seed >> 16) % pool.size();
    order.push_back(pool[i]);
    pool.erase(pool.begin() + (long)i);
  }
  return order;
}

int Game::challenge_kind(int week) const {
  if (state.challenge.week == week && state.challenge.swap >= 0) return state.challenge.swap;
  return challenge_order(week)[0];
}

// How far the week has got, from its Monday up to `d`.
int Game::challenge_progress(int kind, int d) const {
  int total = 0;
  for (int each = monday_of_week(week_of_day(d)); each <= d; each++) {
    const DayLog& log = day(each);
    switch (kind) {
    case kActiveMinutes:
      total += log.active_minutes;
      break;
    case kGlassesBeforeNoon:
      total += (int)std::count_if(log.glass_minutes.begin(), log.glass_minutes.end(),
                                  [](int minute) { return minute < 12 * 60; });
      break;
    case kDosesOnTime:
      total += doses_on_time(each, balance::kOnTimeDoseMin);
      break;
    case kFocusRounds:
      total += log.pomodoro_rounds;
      break;
    case kPerfectDays:
      total += log.perfect;
      break;
    case kTasks:
      total += log.tasks_done;
      break;
    case kWaterDays:
      total += log.glasses() >= state.water_goal;
      break;
    case kActivities:
      total += log.activities;
      break;
    }
  }
  return total;
}

WeeklyChallenge Game::challenge(Time now) const {
  int d = day_of(now);
  int week = week_of_day(d);
  int kind = challenge_kind(week);
  WeeklyChallenge c;
  c.kind = kind;
  c.text = format_challenge(kind);
  c.goal = kChallenges[kind].goal;
  c.progress = std::min(c.goal, challenge_progress(kind, d));
  c.done = state.challenge.week == week && state.challenge.done;
  return c;
}

std::string format_challenge(int kind) {
  if (kind < 0 || kind >= kChallengeKindCount) return "";
  char text[64];
  std::snprintf(text, sizeof(text), kChallenges[kind].text, kChallenges[kind].goal);
  return text;
}

// After every action: the challenge done pays once.
void Game::check_challenge(int d) {
  int week = week_of_day(d);
  Challenge& c = state.challenge;
  if (c.week != week) c = Challenge{week};
  if (c.done) return;
  int kind = challenge_kind(week);
  if (challenge_progress(kind, d) < kChallenges[kind].goal) return;
  c.done = true;
  c.done_day = d;
  earn(Source::Challenge, d);
  emit(EventType::ChallengeDone, week, format_challenge(kind));
}

// After an undo: a challenge that no longer holds gives its reward back (while its week lasts).
void Game::recheck_challenge(int d) {
  Challenge& c = state.challenge;
  if (c.week != week_of_day(d) || !c.done) return;
  int kind = challenge_kind(c.week);
  if (challenge_progress(kind, std::max(d, c.done_day)) >= kChallenges[kind].goal) return;
  unearn(Source::Challenge, c.done_day);
  c.done = false;
  c.done_day = -1;
}

// ------------------------------------------------------------ swapping it

int Game::challenge_reroll_price(Time now) const {
  int week = week_of_day(day_of(now));
  const Challenge& c = state.challenge;
  if (level() < balance::kRerollLevel) return 0;
  if (c.week == week && (c.swap >= 0 || c.done)) return 0; // swapped already, or done
  return balance::kChallengeRerollPrice;
}

bool Game::reroll_challenge(Time now) {
  tick(now);
  int price = challenge_reroll_price(now);
  if (price == 0 || state.wallet.coins < price) return false;
  int d = day_of(now);
  int week = week_of_day(d);
  // The next in the week's order that isn't met already (a met one would pay straight away).
  int kind = -1;
  for (int each : challenge_order(week))
    if (each != challenge_kind(week) && challenge_progress(each, d) < kChallenges[each].goal) {
      kind = each;
      break;
    }
  if (kind < 0) return false;
  Challenge& c = state.challenge;
  if (c.week != week) c = Challenge{week};
  c.swap = kind;
  state.wallet.coins -= price;
  emit(EventType::ChallengeRerolled, week, format_challenge(kind));
  needs_save = true;
  return true;
}

void Game::undo_reroll_challenge(Time now) {
  tick(now);
  Challenge& c = state.challenge;
  if (c.week != week_of_day(day_of(now)) || c.swap < 0 || c.done) return; // done since: it has paid
  c.swap = -1;
  state.wallet.coins += balance::kChallengeRerollPrice;
  needs_save = true;
}

} // namespace pet
