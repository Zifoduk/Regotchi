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

// Hydration: 25 points lost for every glass you are behind the day's schedule.
// The schedule ramps from no glasses at 08:00 to the full goal at 21:00.
static int hydration_stat(const Game& game, Time now) {
  float ramp = (float)(day_minute(now) - balance::kWaterRampStartMin) /
               (float)(balance::kWaterRampEndMin - balance::kWaterRampStartMin);
  float expected = game.state.water_goal * std::clamp(ramp, 0.f, 1.f);
  float drunk = (float)game.day(day_of(now)).glasses();
  float behind = std::max(0.f, expected - drunk);
  return percent(100.f - 25.f * behind);
}

// Energy: today's movement plus half of yesterday's, against the daily goal.
static int energy_stat(const Game& game, Time now) {
  int yesterday = day_of(now) - 1;
  float moved = (float)game.active_minutes_today(now) + 0.5f * (float)game.day(yesterday).active_minutes;
  return percent(20.f + 80.f * moved / (float)std::max(1, game.state.activity_goal));
}

// Health: 20 points lost for every vitamin dose missed in the last 7 days
// (a dose today only counts as missed 2 hours after its time).
static int health_stat(const Game& game, Time now) {
  const State& state = game.state;
  int today = day_of(now);
  int vitamin_count = (int)state.vitamins.size();
  int missed = 0;
  int first_day = std::max(day_of(state.adopted_at), today - 7);
  for (int d = first_day; d < today; d++)
    for (int i = 0; i < vitamin_count; i++)
      if (!game.day(d).took_vitamin(i)) missed++;
  for (int i = 0; i < vitamin_count; i++) {
    bool late = day_minute(now) > state.vitamins[i].minute + balance::kVitaminGraceMin;
    if (late && !game.day(today).took_vitamin(i)) missed++;
  }
  return std::clamp(100 - balance::kHealthPerMissedDose * missed, 0, 100);
}

// Mood: how much of today's task list is done, plus a little affection.
static int mood_stat(const Game& game, Time now) {
  int today = day_of(now);
  std::vector<const Task*> tasks = game.tasks_today(now);
  int done = 0;
  for (const Task* task : tasks)
    if (task->done_day == today) done++;
  int base = tasks.empty() ? 70 : 40 + 60 * done / (int)tasks.size();
  int affection = std::min(20, game.day(today).pets * 5);
  return std::clamp(base + affection, 0, 100);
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
  Stats s = stats(now);
  int lowest = std::min({s.hydration, s.energy, s.health, s.mood});
  if (s.health < balance::kSickHealth) return Mood::Sick;
  if (tasks_cleared(now)) return Mood::Happy; // every task done: happy for the rest of the day
  if (s.average() < balance::kSadAverage || lowest < balance::kSadMinimum) return Mood::Sad;
  if (s.average() >= balance::kHappyAverage) return Mood::Happy;
  return Mood::Idle;
}

LifeStage Game::life_stage(Time now) const {
  int days_old = day_of(now) - day_of(state.adopted_at);
  if (days_old < balance::kKittenDays) return LifeStage::Kitten;
  if (days_old < balance::kYoungDays) return LifeStage::Young;
  if (days_old < balance::kAdultDays) return LifeStage::Adult;
  return LifeStage::Elder;
}

} // namespace pet
