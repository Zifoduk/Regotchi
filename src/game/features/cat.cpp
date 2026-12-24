// The cat: its four stats, its mood, its age and its bond with you.
// The stats are never stored: they are worked out fresh from your habits every time.
#include <algorithm>
#include <cmath>

#include "game/game.hpp"

namespace pet {

const char* life_stage_name(LifeStage stage) {
  static const char* const kNames[] = {"Kitten", "Young cat", "Adult", "Wise elder"};
  return kNames[(int)stage];
}

static int percent(float value) {
  return std::clamp((int)std::lround(value), 0, 100);
}

// ------------------------------------------------------------ affection

void Game::pet(Time now) {
  DayLog& today = edit_day(day_of(now));
  today.pets++;
  if (today.pets <= balance::kMaxPetsPerDay) state.bond += balance::kBondPerPet;
  emit(EventType::Petted, today.pets);
  check_goals(now);
}

void Game::play(Time now) {
  DayLog& today = edit_day(day_of(now));
  today.pets++;
  if (today.pets <= balance::kMaxPetsPerDay) state.bond += balance::kBondPerPet;
  emit(EventType::Played, today.pets);
  check_goals(now);
}

int Game::bond_level() const {
  return state.bond / balance::kBondPerLevel + 1;
}

// ------------------------------------------------------------ stats

// Glasses behind the day's schedule, which ramps from no glasses at 08:00 to the full goal at 21:00.
static float glasses_behind(const Game& game, Time now) {
  float ramp = (float)(day_minute(now) - balance::kWaterRampStartMin) /
               (float)(balance::kWaterRampEndMin - balance::kWaterRampStartMin);
  float expected = game.state.water_goal * std::clamp(ramp, 0.f, 1.f);
  float drunk = (float)game.day(day_of(now)).glasses();
  return std::max(0.f, expected - drunk);
}

// Hydration: 25 points lost for every glass you are behind the day's schedule.
static int hydration_stat(const Game& game, Time now) {
  return percent(100.f - 25.f * glasses_behind(game, now));
}

// Movement counted towards energy: today's plus half of yesterday's.
static float moved_minutes(const Game& game, Time now) {
  int yesterday = day_of(now) - 1;
  return (float)game.active_minutes_today(now) + 0.5f * (float)game.day(yesterday).active_minutes;
}

// Energy: today's movement plus half of yesterday's, against the daily goal.
static int energy_stat(const Game& game, Time now) {
  return percent(20.f + 80.f * moved_minutes(game, now) / (float)std::max(1, game.state.activity_goal));
}

// Vitamin doses missed on a day: every untaken one on a past day; today, only those more than
// balance::kVitaminGraceMin late.
static int missed_doses_on(const Game& game, int day, Time now) {
  int missed = 0;
  for (int i = 0; i < (int)game.state.vitamins.size(); i++) {
    if (game.day(day).took_vitamin(i)) continue;
    bool late = day_minute(now) > game.state.vitamins[i].minute + balance::kVitaminGraceMin;
    if (day < day_of(now) || late) missed++;
  }
  return missed;
}

// The first day health looks back to on `day`: a week before it, but not before the cat was adopted.
static int health_first_day(const Game& game, int day) {
  return std::max(day_of(game.state.adopted_at), day - 7);
}

static int health_for(int missed_doses) {
  return std::clamp(100 - balance::kHealthPerMissedDose * missed_doses, 0, 100);
}

// Health: 20 points lost for every vitamin dose missed in the last 7 days
// (a dose today only counts as missed 2 hours after its time).
static int health_stat(const Game& game, Time now) {
  int today = day_of(now);
  int missed = 0;
  for (int d = health_first_day(game, today); d <= today; d++) missed += missed_doses_on(game, d, now);
  return health_for(missed);
}

// Mood: how much of today's task list is done, plus a little affection and today's treats, less hunger.
static int mood_stat(const Game& game, Time now) {
  int today = day_of(now);
  std::vector<const Task*> tasks = game.tasks_today(now);
  int done = 0;
  for (const Task* task : tasks)
    if (task->done_day == today) done++;
  int base = tasks.empty() ? 70 : 40 + 60 * done / (int)tasks.size();
  int affection = std::min(balance::kMoodMaxAffection, game.day(today).pets * balance::kMoodPerPet);
  int treats = game.day(today).mood_bonus; // meals and treats (features/pantry.cpp)
  int hunger = game.hungry(now) ? balance::kHungryMoodPenalty : 0;
  return std::clamp(base + affection + treats - hunger, 0, 100);
}

Stats Game::stats(Time now) const {
  Stats s;
  s.hydration = hydration_stat(*this, now);
  s.energy = energy_stat(*this, now);
  s.health = health_stat(*this, now);
  s.mood = mood_stat(*this, now);

  // An overdue weigh-in drags every stat down until you step on the scale.
  if (weight(now).weigh_in_due) {
    s.hydration = (int)(s.hydration * balance::kOverduePenalty);
    s.energy = (int)(s.energy * balance::kOverduePenalty);
    s.health = (int)(s.health * balance::kOverduePenalty);
    s.mood = (int)(s.mood * balance::kOverduePenalty);
  }
  return s;
}

// ------------------------------------------------------------ mood and age

bool Game::is_night(Time now) const {
  int minute = minute_of_day(now);
  return minute >= balance::kNightStartMin || minute < balance::kNightEndMin;
}

// Checked in this order: the first that matches wins. An ignored reminder shows its own sad face.
Mood Game::mood(Time now) const {
  if (activity_running()) return Mood::Active;
  if (is_night(now) && !state.alarm.ringing) return Mood::Sleep;
  Ignored left = ignored(now);
  if (left.water) return Mood::Thirsty;
  if (left.vitamin) return Mood::Unwell;
  if (left.weigh_in) return Mood::Heavy;
  if (left.activity) return Mood::Restless;
  if (hungry(now)) return Mood::Hungry;
  Stats s = stats(now);
  int lowest = std::min({s.hydration, s.energy, s.health, s.mood});
  if (s.health < balance::kSickHealth) return Mood::Sick;
  if (tasks_cleared(now)) return Mood::Happy; // every task done: happy for the rest of the day
  if (s.average() < balance::kSadAverage || lowest < balance::kSadMinimum) return Mood::Sad;
  if (s.average() >= balance::kHappyAverage) return Mood::Happy;
  return Mood::Idle;
}

CatReport Game::cat_report(Time now) const {
  CatReport report;
  int today = day_of(now);
  report.mood = mood(now);
  report.stats = stats(now);
  report.weigh_in_overdue = weight(now).weigh_in_due;
  report.tasks_cleared = tasks_cleared(now);

  report.glasses = day(today).glasses();
  report.water_goal = state.water_goal;
  report.glasses_behind = (int)std::ceil(glasses_behind(*this, now));

  report.active_minutes = active_minutes_today(now);
  report.yesterday_minutes = day(today - 1).active_minutes;
  report.activity_goal = state.activity_goal;
  report.minutes_to_full = std::max(0, (int)std::ceil((float)state.activity_goal - moved_minutes(*this, now)));

  for (int d = health_first_day(*this, today); d <= today; d++) {
    int missed = missed_doses_on(*this, d, now);
    report.missed_doses += missed;
    if (missed > 0) report.missed_days++;
  }
  report.late_today = missed_doses_on(*this, today, now);
  // Taking every dose from today on, a missed day stops counting a week after it. Look ahead day by day
  // until the misses still counted leave the cat well, then none at all.
  report.days_to_well = -1;
  for (int ahead = 0;; ahead++) {
    int missed = 0;
    for (int d = health_first_day(*this, today + ahead); d < today; d++) missed += missed_doses_on(*this, d, now);
    if (report.days_to_well < 0 && health_for(missed) >= balance::kSickHealth) report.days_to_well = ahead;
    if (missed == 0) {
      report.days_to_full = ahead;
      break;
    }
  }

  std::vector<const Task*> tasks = tasks_today(now);
  report.tasks = (int)tasks.size();
  for (const Task* task : tasks)
    if (task->done_day == today) report.tasks_done++;
  report.pets = day(today).pets;
  report.pets_wanted = balance::kMoodMaxAffection / balance::kMoodPerPet;
  report.hungry = hungry(now);
  report.meals_left = meals_left();
  report.treats = day(today).mood_bonus;
  return report;
}

LifeStage Game::life_stage(Time now) const {
  return life_stage_on(day_of(now));
}

LifeStage Game::life_stage_on(int day) const {
  int days_old = day - day_of(state.adopted_at);
  if (days_old < balance::kKittenDays) return LifeStage::Kitten;
  if (days_old < balance::kYoungDays) return LifeStage::Young;
  if (days_old < balance::kAdultDays) return LifeStage::Adult;
  return LifeStage::Elder;
}

} // namespace pet
