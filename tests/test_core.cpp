// Unit tests for the game rules. Run: ctest --test-dir build  (or ./build/core_tests)
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "game/balance.hpp"
#include "game/features/task_parse.hpp"
#include "game/game.hpp"
#include "hal/audio_mixer.hpp"

using namespace pet;

static int g_failed = 0, g_checks = 0;
#define CHECK(cond)                                                                                                    \
  do {                                                                                                                 \
    g_checks++;                                                                                                        \
    if (!(cond)) {                                                                                                     \
      g_failed++;                                                                                                      \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                    \
    }                                                                                                                  \
  } while (0)
#define CHECK_EQ(a, b)                                                                                                 \
  do {                                                                                                                 \
    g_checks++;                                                                                                        \
    auto va_ = (a);                                                                                                    \
    auto vb_ = (b);                                                                                                    \
    if (!(va_ == vb_)) {                                                                                               \
      g_failed++;                                                                                                      \
      std::printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, (long long)va_,               \
                  (long long)vb_);                                                                                     \
    }                                                                                                                  \
  } while (0)

static std::vector<std::pair<const char*, std::function<void()>>> g_tests;
#define TEST(name)                                                                                                     \
  static void name();                                                                                                  \
  static const bool reg_##name = (g_tests.push_back({#name, name}), true);                                             \
  static void name()

// Friday 2026-12-11 is a convenient fixed start.
static Time at(int day_offset, int hour, int minute = 0) {
  return make_time(2026, 12, 11, hour, minute) + (Time)day_offset * kDay;
}

static bool has_event(const std::vector<Event>& ev, EventType t) {
  for (auto& e : ev)
    if (e.type == t) return true;
  return false;
}

static Game fresh(Time now = at(0, 9)) {
  Game g;
  g.new_game(now);
  return g;
}

// Time an activity: start at hour:00 and finish `minutes` later.
static int move(Game& g, int d, int hour, int minutes, int type = 0) {
  g.activity_start(type, at(d, hour));
  return g.activity_finish(at(d, hour) + minutes * kMinute);
}

// Do every daily goal on a given day.
static void perfect_day(Game& g, int d) {
  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(d, 10 + i % 8));
  g.take_vitamin(0, at(d, 9, 30));
  move(g, d, 18, 30);
}

// ------------------------------------------------------------------ time

TEST(time_helpers) {
  CHECK_EQ(weekday_of_day(day_of(at(0, 12))), 4); // Friday
  CHECK_EQ(day_of(at(1, 3)), day_of(at(0, 12)));  // 03:00 still belongs to the previous day
  CHECK_EQ(day_of(at(1, 4)), day_of(at(0, 12)) + 1);
  CHECK_EQ(day_minute(at(1, 1)), 25 * 60);
  int y, m, d;
  date_of(at(0, 12), y, m, d);
  CHECK(y == 2026 && m == 12 && d == 11);
}

// ------------------------------------------------------------------ stats

TEST(hydration_follows_schedule) {
  Game g = fresh(at(0, 7));
  g.log_weight(80, at(0, 7)); // avoid the overdue-weigh-in penalty
  CHECK_EQ(g.stats(at(0, 8)).hydration, 100);
  CHECK_EQ(g.stats(at(0, 21)).hydration, 0); // 8 glasses behind
  for (int i = 0; i < 6; i++) g.drink(at(0, 20));
  CHECK_EQ(g.stats(at(0, 21)).hydration, 50); // 2 behind
  g.drink(at(0, 20));
  g.drink(at(0, 20));
  CHECK_EQ(g.stats(at(0, 21)).hydration, 100);
}

TEST(health_drops_with_missed_vitamins) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8));
  CHECK_EQ(g.stats(at(0, 10)).health, 100);
  CHECK_EQ(g.stats(at(0, 11, 30)).health, 80); // more than 2 h late
  g.take_vitamin(0, at(0, 11, 40));
  CHECK_EQ(g.stats(at(0, 12)).health, 100);
  g.log_weight(80, at(3, 8));
  CHECK_EQ(g.stats(at(3, 8)).health, 60); // days 1 and 2 missed
}

TEST(overdue_weigh_in_penalises_stats) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8));
  int before = g.stats(at(6, 8)).mood;
  int after = g.stats(at(7, 8)).mood;
  CHECK(g.weight(at(7, 8)).weigh_in_due);
  CHECK(after < before);
}

TEST(mood_states) {
  Game g = fresh(at(0, 8));
  CHECK(g.mood(at(0, 23, 30)) == Mood::Sleep);
  g.log_weight(80, at(0, 8));
  perfect_day(g, 0);
  CHECK(g.mood(at(0, 19)) == Mood::Happy);
  Game s = fresh(at(0, 8));
  s.log_weight(80, at(0, 8));
  CHECK(s.mood(at(3, 21)) == Mood::Sick); // a run of missed vitamins
}

// ------------------------------------------------------------------ rewards

TEST(drinking_rewards_and_undo) {
  Game g = fresh();
  g.drink(at(0, 10));
  CHECK_EQ(g.state.xp, balance::kRewardGlass.xp);
  CHECK_EQ(g.state.coins, balance::kRewardGlass.coins);
  CHECK(g.undo_drink(at(0, 10)));
  CHECK_EQ(g.state.xp, 0);
  CHECK_EQ(g.state.coins, 0);
  CHECK(!g.undo_drink(at(0, 10)));
  for (int i = 0; i < 20; i++) g.drink(at(0, 11)); // rewards stop after goal + 4
  CHECK_EQ(g.day(day_of(at(0, 11))).glasses(), 20);
}

TEST(level_up) {
  Game g = fresh();
  g.take_events();
  for (int i = 0; i < 10; i++) g.drink(at(0, 12));
  g.take_vitamin(0, at(0, 12));
  move(g, 0, 13, 90);
  CHECK(g.state.level >= 2);
  CHECK(g.state.xp < g.xp_for_next_level());
}

TEST(perfect_day_doubles_coins) {
  Game g = fresh(at(0, 8));
  g.take_events();
  perfect_day(g, 0);
  auto ev = g.take_events();
  CHECK(has_event(ev, EventType::PerfectDay));
  CHECK(g.day(day_of(at(0, 12))).perfect);
}

TEST(quests_are_stable_and_complete) {
  Game g = fresh();
  auto q1 = g.quests(at(0, 9));
  auto q2 = g.quests(at(0, 20));
  CHECK_EQ(q1.size(), 3u);
  for (size_t i = 0; i < q1.size(); i++) CHECK_EQ(q1[i].kind, q2[i].kind);
  bool differs = false;
  for (int d = 1; d < 5; d++)
    if (g.quests(at(d, 9))[0].kind != q1[0].kind) differs = true;
  CHECK(differs);
  g.log_weight(80, at(0, 8));
  perfect_day(g, 0);
  for (int i = 0; i < 3; i++) g.pet(at(0, 19));
  g.drink(at(0, 9));
  g.drink(at(0, 9));
  // Every quest except "finish 2 tasks" and "before noon" ones is now done
  for (auto& q : g.quests(at(0, 20)))
    if (q.kind != 5 && q.kind != 0) CHECK(q.done);
}

// ------------------------------------------------------------------ streaks

TEST(streaks_and_freezes) {
  Game g = fresh(at(0, 8));
  for (int d = 0; d < 7; d++) perfect_day(g, d);
  g.tick(at(7, 8));
  CHECK_EQ(g.state.streaks.overall, 7);
  CHECK_EQ(g.state.streaks.freezes, 1);
  // Day 7 is missed: the freeze is used and the streak survives.
  g.tick(at(8, 8));
  CHECK_EQ(g.state.streaks.overall, 7);
  CHECK_EQ(g.state.streaks.freezes, 0);
  // Day 8 is missed too: no freezes left, so the streak resets.
  g.tick(at(9, 8));
  CHECK_EQ(g.state.streaks.overall, 0);
  CHECK_EQ(g.state.streaks.best_overall, 7);
}

TEST(three_of_four_goals_keep_streak) {
  Game g = fresh(at(0, 8));
  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(0, 12));
  g.take_vitamin(0, at(0, 9));
  // no activity; no tasks counts as met
  g.tick(at(1, 8));
  CHECK_EQ(g.state.streaks.overall, 1);
  CHECK_EQ(g.state.streaks.activity, 0);
}

// ------------------------------------------------------------------ weight

TEST(weight_first_entry_sets_goal) {
  Game g = fresh();
  CHECK(g.weight(at(0, 9)).weigh_in_due);
  g.log_weight(100, at(0, 9));
  auto w = g.weight(at(0, 9));
  CHECK(std::fabs(w.goal - 90.f) < 0.01f);
  CHECK(!w.weigh_in_due);
  CHECK_EQ(w.target_stage, 0);
}

TEST(weight_stage_moves_one_step_per_day) {
  Game g = fresh(at(0, 8));
  g.log_weight(100, at(0, 8));
  g.take_events();
  // Jump straight to the goal weight for a week so the 7-day average is 90.
  for (int d = 1; d <= 7; d++) g.log_weight(90, at(d, 8));
  CHECK_EQ(g.weight(at(7, 8)).target_stage, 4);
  CHECK_EQ(g.state.shown_stage, 4); // one step on each of days 1..4
  Game h = fresh(at(0, 8));
  h.log_weight(100, at(0, 8));
  h.log_weight(90, at(1, 8)); // avg 95 -> target stage 2
  CHECK_EQ(h.weight(at(1, 8)).target_stage, 2);
  CHECK_EQ(h.state.shown_stage, 1);
  h.tick(at(2, 8));
  CHECK_EQ(h.state.shown_stage, 2);
}

TEST(weight_milestones_and_best) {
  Game g = fresh(at(0, 8));
  g.log_weight(100, at(0, 8));
  g.take_events();
  g.log_weight(97.5f, at(1, 8)); // avg 98.75 -> 1 kg milestone
  auto ev = g.take_events();
  CHECK(has_event(ev, EventType::WeightMilestone));
  CHECK(has_event(ev, EventType::NewBestShape));
  CHECK_EQ(g.state.milestones, 1);
  g.log_weight(97.5f, at(1, 9)); // same-day re-weigh replaces and does not double-reward
  CHECK_EQ((int)g.state.weights.size(), 2);
  CHECK_EQ(g.state.milestones, 1);
}

// ------------------------------------------------------------------ tasks, alarm, focus, boss

TEST(tasks_today_and_carry_over) {
  Game g = fresh();
  int d = day_of(at(0, 9));
  int a = g.add_task("Call mum", d, 17 * 60);
  g.add_task("Buy cat food", -1, -1);
  g.add_task("Tomorrow thing", d + 1, -1);
  CHECK_EQ(g.tasks_today(at(0, 9)).size(), 2u);
  g.take_events();
  g.tick(at(0, 17));
  CHECK(has_event(g.take_events(), EventType::TaskDue));
  CHECK_EQ(g.tasks_today(at(1, 9)).size(), 3u); // overdue task carries over
  g.complete_task(a, at(1, 9));
  CHECK_EQ(g.tasks_today(at(2, 9)).size(), 2u);
}

TEST(alarm_rings_snoozes_and_stops) {
  Game g = fresh(at(0, 6)); // Friday
  g.set_alarm(true, 7 * 60);
  g.tick(at(0, 6, 59));
  CHECK(!g.state.alarm.ringing);
  g.tick(at(0, 7, 0));
  CHECK(g.state.alarm.ringing);
  CHECK(g.mood(at(0, 7)) != Mood::Sleep);
  g.alarm_snooze(at(0, 7, 1));
  CHECK(!g.state.alarm.ringing);
  g.tick(at(0, 7, 10));
  CHECK(g.state.alarm.ringing);
  g.alarm_dismiss(at(0, 7, 11));
  CHECK(!g.state.alarm.ringing);
  g.tick(at(1, 7, 0)); // Saturday: weekdays only
  CHECK(!g.state.alarm.ringing);
}

TEST(focus_expedition) {
  Game g = fresh();
  g.focus_start(at(0, 10));
  g.tick(at(0, 10, 24));
  CHECK(g.state.focus.active);
  g.take_events();
  g.tick(at(0, 10, 25));
  CHECK(!g.state.focus.active);
  CHECK(has_event(g.take_events(), EventType::FocusDone));
  g.focus_start(at(0, 11));
  g.focus_abort(at(0, 11, 5));
  CHECK_EQ(g.state.focus.completed, 1);
}

TEST(weekly_boss) {
  Game g = fresh(at(0, 8));
  int hp0 = g.state.boss.hp;
  g.drink(at(0, 9));
  CHECK_EQ(g.state.boss.hp, hp0 - balance::kRewardGlass.damage);
  for (int h = 10; h < 20; h++) move(g, 0, h, 59);
  CHECK_EQ(g.state.boss.hp, 0);
  CHECK_EQ(g.state.boss.defeated, 1);
  g.tick(at(3, 8)); // Monday: a new boss
  CHECK_EQ(g.state.boss.hp, balance::kBossHp);
}

// ------------------------------------------------------------------ activity timer

TEST(activity_timer_excludes_pauses) {
  Game g = fresh(at(0, 8));
  g.activity_start(1, at(0, 9));
  CHECK(g.activity_running());
  CHECK(g.mood(at(0, 9, 5)) == Mood::Active);
  g.activity_pause(at(0, 9, 10));
  CHECK_EQ(g.activity_elapsed(at(0, 9, 20)), 600); // paused time doesn't count
  g.activity_resume(at(0, 9, 20));
  CHECK_EQ(g.active_minutes_today(at(0, 9, 30)), 20);
  CHECK_EQ(g.activity_finish(at(0, 9, 30)), 20);
  CHECK(!g.state.activity.active);
  CHECK_EQ(g.day(day_of(at(0, 9))).active_minutes, 20);
  CHECK_EQ(g.state.last_activity_type, 1);
}

TEST(activity_too_short_and_discard) {
  Game g = fresh(at(0, 8));
  g.take_events();
  g.activity_start(0, at(0, 9));
  CHECK_EQ(g.activity_finish(at(0, 9) + 40), 0);
  CHECK(has_event(g.take_events(), EventType::ActivityTooShort));
  g.activity_start(0, at(0, 10));
  g.activity_discard(at(0, 10, 30));
  CHECK_EQ(g.day(day_of(at(0, 10))).active_minutes, 0);
  CHECK(!g.state.activity.active);
}

TEST(activity_forgotten_pause_auto_finishes) {
  Game g = fresh(at(0, 8));
  g.activity_start(0, at(0, 9));
  g.activity_pause(at(0, 9, 25));
  g.tick(at(0, 9, 54));
  CHECK(g.state.activity.active);
  g.tick(at(0, 9, 55));
  CHECK(!g.state.activity.active);
  CHECK_EQ(g.day(day_of(at(0, 9))).active_minutes, 25);
}

TEST(activity_caps_at_four_hours) {
  Game g = fresh(at(0, 8));
  g.activity_start(0, at(0, 9));
  g.tick(at(0, 13, 1));
  CHECK(!g.activity_running());
  CHECK_EQ(g.activity_elapsed(at(0, 14)), 240 * 60);
  g.activity_resume(at(0, 13, 2)); // can't resume past the cap
  CHECK(!g.activity_running());
  CHECK_EQ(g.activity_finish(at(0, 13, 3)), 240);
}

TEST(activity_counts_for_its_start_day_and_caps_xp) {
  Game g = fresh(at(0, 8));
  g.activity_start(0, at(1, 3, 30)); // 03:30 still belongs to day 0
  g.activity_finish(at(1, 4, 30));
  CHECK_EQ(g.day(day_of(at(0, 12))).active_minutes, 60);
  move(g, 0, 20, 60);
  CHECK_EQ(g.day(day_of(at(0, 12))).activity_xp, balance::kActivityXpDailyCap);
}

// ------------------------------------------------------------------ vitamins, undo, settings

TEST(next_vitamin_and_undo) {
  Game g = fresh(at(0, 8));
  g.state.vitamins.push_back({"Vitamin D", 8 * 60});
  CHECK_EQ(g.next_vitamin(at(0, 8, 30)), 1); // the earliest untaken dose
  CHECK(g.vitamin_due(at(0, 8, 30)));
  CHECK_EQ(g.take_next_vitamin(at(0, 8, 30)), 1);
  CHECK(!g.vitamin_due(at(0, 8, 40)));
  CHECK_EQ(g.take_next_vitamin(at(0, 8, 40)), 0); // early taps count
  CHECK_EQ(g.take_next_vitamin(at(0, 8, 41)), -1);
  int coins = g.state.coins;
  g.undo_vitamin(0, at(0, 8, 42));
  CHECK_EQ(g.vitamins_taken(at(0, 9)), 1);
  CHECK(g.state.coins < coins);
}

TEST(task_undo_and_next_task) {
  Game g = fresh();
  int d = day_of(at(0, 9));
  int a = g.add_task("Call mum", d, 17 * 60);
  int b = g.add_task("Buy cat food", -1, -1);
  CHECK_EQ(g.next_task(at(0, 9))->id, a); // timed tasks first
  g.complete_task(a, at(0, 10));
  CHECK_EQ(g.next_task(at(0, 10))->id, b);
  g.undo_task(a, at(0, 10));
  CHECK_EQ(g.day(d).tasks_done, 0);
  CHECK_EQ(g.next_task(at(0, 10))->id, a);
}

TEST(settings_are_clamped) {
  Game g = fresh();
  g.set_water_goal(100);
  CHECK_EQ(g.state.water_goal, balance::kWaterGoalMax);
  g.set_activity_goal(1);
  CHECK_EQ(g.state.activity_goal, balance::kActivityGoalMinSetting);
  g.set_vitamin_minute(0, -15);
  CHECK_EQ(g.state.vitamins[0].minute, 24 * 60 - 15);
  g.set_brightness(9);
  CHECK_EQ(g.state.settings.brightness, balance::kBrightnessLevels);
  g.set_focus_minutes(10);
  g.focus_start(at(0, 10));
  CHECK_EQ(g.state.focus.end - g.state.focus.start, 10 * kMinute);
}

// ------------------------------------------------------------------ weight plan

TEST(plan_starts_at_first_weigh_in) {
  Game g = fresh(at(0, 8));
  CHECK(!g.plan(at(0, 8)).active);
  g.log_weight(100, at(0, 8));
  PlanInfo p = g.plan(at(0, 8));
  CHECK(p.active);
  CHECK(std::fabs(p.pace - 0.5f) < 0.001f);
  CHECK_EQ(p.goal_day, day_of(at(0, 8)) + 140); // 10 kg at 0.5 kg/week = 20 weeks
  CHECK(std::fabs(g.plan_kg_at(day_of(at(14, 8))) - 99.f) < 0.01f);
}

TEST(plan_target_date_is_capped_for_safety) {
  Game g = fresh(at(0, 8));
  g.log_weight(100, at(0, 8));
  g.set_plan_mode(PlanMode::TargetDate, at(0, 8));
  g.set_plan_target_day(day_of(at(0, 8)) + 28, at(0, 8)); // 10 kg in 4 weeks: too fast
  PlanInfo p = g.plan(at(0, 8));
  CHECK(p.capped);
  CHECK(std::fabs(p.pace - 1.0f) < 0.001f); // 1 % of 100 kg
  g.set_plan_target_day(day_of(at(0, 8)) + 200, at(0, 8));
  CHECK(!g.plan(at(0, 8)).capped);
}

TEST(plan_status_and_weekly_reward) {
  Game g = fresh(at(0, 8));
  g.log_weight(100, at(0, 8));
  g.take_events();
  for (int d = 1; d <= 6; d++) g.log_weight(99.0f, at(d, 8)); // well ahead of 0.5 kg/week
  CHECK_EQ(g.plan(at(6, 9)).status, 1);
  g.tick(at(7, 8)); // plan week 1 ends on day 6
  CHECK(has_event(g.take_events(), EventType::PlanWeekMet));
  PlanInfo p = g.plan(at(7, 9));
  CHECK_EQ(p.weeks_total, 1);
  CHECK_EQ(p.weeks_met, 1);
  for (int d = 7; d <= 13; d++) g.log_weight(101.0f, at(d, 8));
  CHECK_EQ(g.plan(at(13, 9)).status, -1);
}

// Weighing in once a week, exactly on the plan line, must count as on target: the 7-day
// average only holds last week's weigh-in, so it is compared with the line at that date.
TEST(plan_weekly_weigh_ins_on_the_line_are_met) {
  Game g = fresh(at(0, 8));
  g.log_weight(100, at(0, 8));
  for (int w = 1; w <= 4; w++) {
    g.log_weight(100.f - 0.5f * (float)w, at(7 * w, 8));
    CHECK_EQ(g.plan(at(7 * w + 3, 9)).status, 0);
  }
  PlanInfo p = g.plan(at(28, 9));
  CHECK_EQ(p.weeks_total, 4);
  CHECK_EQ(p.weeks_met, 4);
  // Daily weigh-ins on a fast plan: the average lags the line by days, still on track.
  Game f = fresh(at(0, 8));
  f.log_weight(100, at(0, 8));
  f.set_plan_pace(1.0f, at(0, 9));
  for (int d = 1; d <= 20; d++) f.log_weight(100.f - (float)d / 7.f, at(d, 8));
  CHECK_EQ(f.plan(at(20, 9)).status, 0);
  CHECK_EQ(f.plan(at(20, 9)).weeks_met, 2);
}

// ------------------------------------------------------------------ spoken tasks

TEST(parse_spoken_tasks) {
  ParsedTask a = parse_task("Call mum tomorrow at five");
  CHECK(a.title == "Call mum");
  CHECK_EQ(a.day_offset, 1);
  CHECK_EQ(a.minute, 17 * 60);
  ParsedTask b = parse_task("remind me to book the dentist at 9:30 tomorrow");
  CHECK(b.title == "Book the dentist");
  CHECK_EQ(b.minute, 9 * 60 + 30);
  ParsedTask c = parse_task("Buy 5 apples");
  CHECK(c.title == "Buy 5 apples");
  CHECK_EQ(c.minute, -1);
  CHECK_EQ(c.day_offset, -1);
  ParsedTask d = parse_task("water the plants tonight at eight");
  CHECK(d.title == "Water the plants");
  CHECK_EQ(d.minute, 20 * 60);
  CHECK_EQ(d.day_offset, 0);
  ParsedTask e = parse_task("reply to emails at 3 pm");
  CHECK_EQ(e.minute, 15 * 60);
  CHECK(e.title == "Reply to emails");
  ParsedTask f = parse_task("gym at seven thirty in the morning");
  CHECK_EQ(f.minute, 7 * 60 + 30);
  CHECK(f.title == "Gym");
  ParsedTask h = parse_task("lunch with Sam at noon.");
  CHECK_EQ(h.minute, 12 * 60);
  CHECK(h.title == "Lunch with Sam");
}

// ------------------------------------------------------------------ save

TEST(save_round_trip) {
  Game g = fresh(at(0, 8));
  g.log_weight(88.4f, at(0, 8));
  perfect_day(g, 0);
  g.add_task("Water the plants", day_of(at(0, 8)), 18 * 60);
  g.set_alarm(true, 6 * 60 + 45);
  g.pet(at(0, 19));
  g.activity_start(2, at(0, 20));
  g.activity_pause(at(0, 20, 10));
  g.set_plan_mode(PlanMode::TargetDate, at(0, 20));
  g.set_sound(false);
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK_EQ(h.state.tasks.size(), 1u);
  CHECK(h.state.tasks[0].title == "Water the plants");
  CHECK(h.state.vitamins[0].name == "Multivitamin");
  CHECK_EQ(h.stats(at(0, 20)).hydration, g.stats(at(0, 20)).hydration);
  CHECK(h.state.activity.active);
  CHECK_EQ(h.activity_elapsed(at(0, 21)), 600);
  CHECK(h.state.plan.mode == PlanMode::TargetDate);
  CHECK(!h.state.settings.sound);
  CHECK(!h.deserialize("garbage"));
  CHECK(!h.deserialize("version 999\n"));
}

TEST(audio_mixer_tones_and_clips) {
  hal::AudioMixer m(1000);
  std::vector<int16_t> out(hal::kAudioRate);
  CHECK(m.idle());

  // A 10 ms tone is 220 samples of square wave, then silence.
  m.add_tone(1000, 10);
  CHECK(!m.idle());
  m.fill(out.data(), 300);
  CHECK_EQ(out[0], 1000);
  CHECK_EQ(out[12], -1000); // 11.025 samples per half cycle at 1 kHz
  CHECK(m.idle());
  CHECK_EQ(out[220], 0);

  // A clip plays once at tone loudness (reference RMS 8192) and mixes over a tone.
  const int16_t clip[] = {8192, -8192, 4096};
  m.play_clip(clip, 3, false);
  m.fill(out.data(), 4);
  CHECK_EQ(out[0], 1000);
  CHECK_EQ(out[1], -1000);
  CHECK_EQ(out[2], 500);
  CHECK_EQ(out[3], 0);
  CHECK(m.idle());

  // A rest is silence that still takes its time.
  m.add_tone(0, 1);
  m.fill(out.data(), 21);
  CHECK_EQ(out[0], 0);
  CHECK(!m.idle());
  m.fill(out.data(), 1);
  CHECK(m.idle());

  // A looping clip repeats until stopped.
  m.play_clip(clip, 3, true);
  m.fill(out.data(), 7);
  CHECK_EQ(out[3], 1000);
  CHECK_EQ(out[6], 1000);
  CHECK(!m.idle());
  m.stop_clip();
  CHECK(m.idle());

  // The mix is clamped rather than wrapping around.
  hal::AudioMixer loud(30000);
  const int16_t peak[] = {32767};
  loud.play_clip(peak, 1, false);
  loud.add_tone(500, 100);
  loud.fill(out.data(), 1);
  CHECK_EQ(out[0], 32767);

  // Volume scales tones and clips on a squared curve: 50% is 25%, so 250 from the tone plus 250 from the clip.
  m.add_tone(1000, 10, 50);
  m.play_clip(clip, 1, false, 50);
  m.fill(out.data(), 1);
  CHECK_EQ(out[0], 500);
}

int main() {
  for (auto& [name, fn] : g_tests) {
    int before = g_failed;
    fn();
    std::printf("%s %s\n", g_failed == before ? "ok  " : "FAIL", name);
  }
  std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
  return g_failed ? 1 : 0;
}

// ------------------------------------------------------------------ settings

TEST(volume_settings) {
  Game g = fresh();
  g.set_volume(kSoundTouch, 150);
  CHECK_EQ(g.state.settings.volume[kSoundTouch], 100);
  g.set_volume(kSoundAlarm, -10);
  CHECK_EQ(g.state.settings.volume[kSoundAlarm], 0);
  g.set_volume(kSoundMisc, 30);
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK_EQ(h.state.settings.volume[kSoundMisc], 30);
  CHECK_EQ(h.state.settings.volume[kSoundAlarm], 0);
}
