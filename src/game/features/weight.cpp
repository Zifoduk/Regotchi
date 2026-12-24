// Weight: weigh-ins, the 7-day average, milestones and the cat's body shape.
// The cat's body follows your 7-day average from "starting shape" (stage 0)
// to "goal reached" (the last stage), changing at most one stage a day.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "game/game.hpp"

namespace pet {

static bool sensible_kg(float kg) {
  return kg >= 20.f && kg <= 400.f;
}
static float round_to_tenth(float kg) {
  return std::round(kg * 10.f) / 10.f;
}

void Game::log_weight(float kg, Time now) {
  tick(now);
  if (!sensible_kg(kg)) return;
  int d = day_of(now);
  bool first_ever = state.weights.empty();

  // One entry per day: a second weigh-in on the same day replaces the first.
  auto same_day = std::find_if(state.weights.begin(), state.weights.end(),
                               [d](const WeightEntry& entry) { return entry.day == d; });
  if (same_day != state.weights.end())
    same_day->kg = kg;
  else
    state.weights.push_back({d, kg});
  std::sort(state.weights.begin(), state.weights.end(),
            [](const WeightEntry& a, const WeightEntry& b) { return a.day < b.day; });

  if (first_ever) {
    state.start_kg = kg;
    state.goal_kg = round_to_tenth(kg * balance::kDefaultGoalFraction);
    state.best_avg = kg;
    restart_plan(now);
  }

  DayLog& today = edit_day(d);
  if (!today.weighed) { // one reward a day, and a bonus within the hour of the reminder
    today.weighed = true;
    earn(Source::WeighIn, d);
    if (std::abs(day_minute(now) - state.weigh_in_minute) <= balance::kOnTimeWeighInMin)
      earn(Source::OnTime, d, on_time_bonus(Source::WeighIn));
  }

  float average = average_kg(d);
  if (!first_ever && average < state.best_avg - 0.05f) {
    state.best_avg = average;
    emit(EventType::NewBestShape, (int)std::lround(average * 10));
  }

  // A reward for every whole kilogram the average has dropped.
  int kg_lost = (int)std::floor((state.start_kg - average) / balance::kMilestoneKg + 1e-4f);
  while (state.milestones < kg_lost) {
    state.milestones++;
    earn(Source::WeightMilestone, d);
    emit(EventType::WeightMilestone, state.milestones);
  }

  emit(EventType::WeightLogged, (int)std::lround(kg * 10));
  check_goals(now);
}

void Game::set_weigh_in_minute(int minute) {
  state.weigh_in_minute = wrap_minute(minute);
  needs_save = true;
}

void Game::set_weight_goal(float kg, Time now) {
  if (!sensible_kg(kg)) return;
  state.goal_kg = round_to_tenth(kg);
  if (state.plan.start_day >= 0) restart_plan(now);
  needs_save = true;
}

WeekAverage Game::weekly_average(int d) const {
  WeekAverage result;
  float sum = 0, sum_of_days = 0;
  int count = 0;
  float latest_kg = 0;
  int latest_day = d;
  for (const WeightEntry& entry : state.weights) { // oldest first
    if (entry.day > d) break;
    result.has_data = true;
    latest_kg = entry.kg;
    latest_day = entry.day;
    if (entry.day > d - 7) { // within the 7 days up to d
      sum += entry.kg;
      sum_of_days += (float)entry.day;
      count++;
    }
  }
  if (count > 0) {
    result.kg = sum / (float)count;
    result.mean_day = sum_of_days / (float)count;
  } else {
    result.kg = latest_kg; // no weigh-in this week: use the most recent one
    result.mean_day = (float)latest_day;
  }
  return result;
}

// The 7-day average, or the newest weigh-in if there is none on or before that day.
float Game::average_kg(int d) const {
  WeekAverage average = weekly_average(d);
  if (average.has_data) return average.kg;
  return state.weights.empty() ? 0.f : state.weights.back().kg;
}

WeightInfo Game::weight(Time now) const {
  WeightInfo info;
  int d = day_of(now);
  info.has_data = !state.weights.empty();
  info.shown_stage = state.shown_stage;
  if (!info.has_data) return info;

  info.latest = state.weights.back().kg;
  info.days_since = d - state.weights.back().day;
  info.avg7 = average_kg(d);
  info.start = state.start_kg;
  info.goal = state.goal_kg;
  info.best_avg = state.best_avg;
  info.lost = state.start_kg - info.avg7;
  info.weigh_in_due = info.days_since >= balance::kWeighInIntervalDays;

  // Body stage: how far the average has come from the start to the goal, in stages.
  float span = state.start_kg - state.goal_kg;
  float progress = span > 0.01f ? (state.start_kg - info.avg7) / span : 0.f; // 0 = start, 1 = goal
  int last_stage = balance::kBodyStages - 1;
  info.target_stage = std::clamp((int)std::floor(progress * last_stage + 1e-4f), 0, last_stage);
  return info;
}

// Move the shown body one stage towards the target, at most once a day.
void Game::update_body_stage(Time now) {
  int d = day_of(now);
  WeightInfo info = weight(now);
  if (!info.has_data || info.target_stage == state.shown_stage || state.stage_step_day == d) return;
  state.shown_stage += info.target_stage > state.shown_stage ? 1 : -1;
  state.stage_step_day = d;
  emit(EventType::StageChanged, state.shown_stage);
}

// Once a second: the daily weigh-in reminder at the chosen time, if you haven't weighed in yet today.
// (A weigh-in is only *required* weekly: see weigh_in_due.)
void Game::tick_weigh_in_reminder(Time now) {
  if (quiet_hours(now)) return;
  DayLog& today = edit_day(day_of(now));
  if (today.weigh_reminded || today.weighed || day_minute(now) < state.weigh_in_minute) return;
  today.weigh_reminded = true;
  emit(EventType::WeighInDue);
}

} // namespace pet
