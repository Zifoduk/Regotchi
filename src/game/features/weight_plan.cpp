// Weight plan: a straight line from your starting weight down to your goal.
// You pick either a weekly pace or a target date (the pace is then worked out).
// The plan restarts from today's average whenever you change it, and each plan
// week that ends on target is rewarded.
#include <algorithm>
#include <cmath>

#include "game/game.hpp"

namespace pet {

struct Pace {
  float kg_per_week;
  bool capped;  // the user's choice was faster than is safe, so we slowed it down
};

// The pace the plan really uses: the chosen pace, or in TargetDate mode the pace that
// reaches the goal on the chosen date. Never faster than 1 % of body weight a week.
static Pace plan_pace(const State& state) {
  const WeightPlan& plan = state.plan;
  float max_pace = std::max(balance::kMinPaceKgWeek, plan.start_kg * balance::kMaxPaceFraction);
  float wanted = plan.pace;
  if (plan.mode == PlanMode::TargetDate) {
    float to_lose = std::max(0.f, plan.start_kg - state.goal_kg);
    int days = plan.target_day - plan.start_day;
    wanted = days > 0 ? to_lose / ((float)days / 7.f) : max_pace;
  }
  Pace pace;
  pace.capped = wanted > max_pace + 1e-4f;
  pace.kg_per_week = std::clamp(wanted, balance::kMinPaceKgWeek, max_pace);
  return pace;
}

struct Trend {
  bool has_data = false;
  float kg_today = 0;     // the fitted line's value today
  float kg_per_week = 0;  // kg lost a week (negative = gaining)
};

// Where your weight is heading: a straight line fitted (least squares) to the weigh-ins of
// the last few weeks. Needs weigh-ins far enough apart for the slope to mean something.
static Trend fit_trend(const std::vector<WeightEntry>& weights, int today) {
  Trend trend;
  float count = 0, sum_x = 0, sum_kg = 0, sum_xx = 0, sum_x_kg = 0;
  int first_day = today, last_day = today - balance::kTrendDays;
  for (const WeightEntry& entry : weights) {
    if (entry.day > today || entry.day <= today - balance::kTrendDays) continue;
    float x = (float)(entry.day - today);  // days from today, so the line's start is its value today
    count++;
    sum_x += x;
    sum_kg += entry.kg;
    sum_xx += x * x;
    sum_x_kg += x * entry.kg;
    first_day = std::min(first_day, entry.day);
    last_day = std::max(last_day, entry.day);
  }
  if (count < 2 || last_day - first_day < balance::kTrendMinSpanDays) return trend;
  float slope_per_day = (count * sum_x_kg - sum_x * sum_kg) / (count * sum_xx - sum_x * sum_x);
  trend.has_data = true;
  trend.kg_today = (sum_kg - slope_per_day * sum_x) / count;
  trend.kg_per_week = -slope_per_day * 7.f;
  return trend;
}

float Game::plan_kg_at(float d) const {
  if (state.plan.start_day < 0) return 0;
  float weeks = (d - (float)state.plan.start_day) / 7.f;
  float kg = state.plan.start_kg - plan_pace(state).kg_per_week * weeks;
  // The line stops at the goal. (Not std::clamp: the goal may be set above the start.)
  return std::max(state.goal_kg, std::min(state.plan.start_kg, kg));
}

// Was the 7-day average on or under the plan line at the end of this plan week?
bool Game::plan_week_met(int end_day) const {
  WeekAverage average = weekly_average(end_day);
  return average.has_data && average.kg <= plan_kg_at(average.mean_day) + balance::kPlanToleranceKg;
}

PlanInfo Game::plan(Time now) const {
  PlanInfo info;
  const WeightPlan& plan = state.plan;
  if (plan.start_day < 0 || state.weights.empty()) return info;  // no plan yet
  int today = day_of(now);
  info.active = true;
  info.mode = plan.mode;

  Pace pace = plan_pace(state);
  info.pace = pace.kg_per_week;
  info.capped = pace.capped;
  float to_lose = std::max(0.f, plan.start_kg - state.goal_kg);
  info.goal_day = plan.start_day + (int)std::ceil(to_lose / info.pace * 7.f);
  info.planned_today = plan_kg_at(today);

  // Ahead or behind: compare the average with the plan line at the average's own date.
  WeekAverage average = weekly_average(today);
  info.diff = average.kg - plan_kg_at(average.mean_day);
  if (info.diff > balance::kPlanToleranceKg) info.status = -1;        // behind
  else if (info.diff < -balance::kPlanToleranceKg) info.status = 1;   // ahead
  else info.status = 0;                                              // on track

  int week = std::max(0, (today - plan.start_day) / 7);
  info.week_end_day = plan.start_day + week * 7 + 6;
  info.week_target = plan_kg_at(info.week_end_day);

  // Count the finished plan weeks, and how many of them ended on target.
  for (int end = plan.start_day + 6; end < today; end += 7) {
    if (!weekly_average(end).has_data) continue;
    info.weeks_total++;
    if (plan_week_met(end)) info.weeks_met++;
  }

  Trend trend = fit_trend(state.weights, today);
  info.has_trend = trend.has_data;
  info.trend_pace = trend.kg_per_week;
  info.trend_kg = trend.kg_today;

  // The pace that still reaches the goal on the goal date, starting from the 7-day average
  // (at the average's own date, as above).
  info.goal_reached = average.kg <= state.goal_kg;
  float days_left = (float)info.goal_day - average.mean_day;
  if (!info.goal_reached && info.goal_day > today && days_left > 0) {
    info.has_required = true;
    info.required_pace = (average.kg - state.goal_kg) / (days_left / 7.f);
    info.required_kg = average.kg - info.required_pace * ((float)today - average.mean_day) / 7.f;
  }
  return info;
}

// Start the line again from today and today's average weight.
void Game::restart_plan(Time now) {
  int d = day_of(now);
  state.plan.start_day = d;
  state.plan.start_kg = state.weights.empty() ? 0.f : average_kg(d);
  needs_save = true;
}

void Game::set_plan_mode(PlanMode mode, Time now) {
  if (state.plan.mode == mode) return;
  if (mode == PlanMode::TargetDate && state.plan.target_day < 0) {
    // First time in date mode: start from the date the current pace would reach.
    PlanInfo info = plan(now);
    state.plan.target_day = info.active ? info.goal_day : day_of(now) + 12 * 7;
  }
  state.plan.mode = mode;
  restart_plan(now);
}

void Game::set_plan_pace(float kg_per_week, Time now) {
  float rounded = std::round(kg_per_week * 20.f) / 20.f;  // to the nearest 0.05 kg
  state.plan.pace = std::max(balance::kMinPaceKgWeek, rounded);
  restart_plan(now);
}

void Game::set_plan_target_day(int d, Time now) {
  state.plan.target_day = std::max(day_of(now) + 7, d);  // at least a week away
  restart_plan(now);
}

// Called when a day ends: on the last day of each plan week, reward keeping to the plan.
void Game::reward_plan_week(int d) {
  const WeightPlan& plan = state.plan;
  if (plan.start_day < 0 || d <= plan.start_day) return;
  bool last_day_of_plan_week = (d - plan.start_day) % 7 == 6;
  if (!last_day_of_plan_week || !plan_week_met(d)) return;
  give_reward(d, balance::kRewardPlanWeek);
  emit(EventType::PlanWeekMet, (d - plan.start_day) / 7 + 1);
}

}  // namespace pet
