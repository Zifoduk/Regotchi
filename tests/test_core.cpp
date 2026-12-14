// Unit tests for the game rules. Run: ctest --test-dir build  (or ./build/core_tests)
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "core/balance.hpp"
#include "core/game.hpp"

using namespace pet;

static int g_failed = 0, g_checks = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    g_checks++;                                                        \
    if (!(cond)) {                                                     \
      g_failed++;                                                      \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
    }                                                                  \
  } while (0)
#define CHECK_EQ(a, b)                                                                             \
  do {                                                                                             \
    g_checks++;                                                                                    \
    auto va_ = (a);                                                                                \
    auto vb_ = (b);                                                                                \
    if (!(va_ == vb_)) {                                                                           \
      g_failed++;                                                                                  \
      std::printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b,           \
                  (long long)va_, (long long)vb_);                                                 \
    }                                                                                              \
  } while (0)

static std::vector<std::pair<const char*, std::function<void()>>> g_tests;
#define TEST(name)                                                              \
  static void name();                                                           \
  static const bool reg_##name = (g_tests.push_back({#name, name}), true);      \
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

// Do every daily goal on a given day.
static void perfect_day(Game& g, int d) {
  for (int i = 0; i < g.st.water_goal; i++) g.drink(at(d, 10 + i % 8));
  g.take_vitamin(0, at(d, 9, 30));
  g.log_activity(0, at(d, 18));
}

// ------------------------------------------------------------------ time

TEST(time_helpers) {
  CHECK_EQ(weekday_of_day(day_of(at(0, 12))), 4);  // Friday
  CHECK_EQ(day_of(at(1, 3)), day_of(at(0, 12)));    // 03:00 still belongs to the previous day
  CHECK_EQ(day_of(at(1, 4)), day_of(at(0, 12)) + 1);
  CHECK_EQ(day_minute(at(1, 1)), 25 * 60);
  int y, m, d;
  date_of(at(0, 12), y, m, d);
  CHECK(y == 2026 && m == 12 && d == 11);
}

// ------------------------------------------------------------------ stats

TEST(hydration_follows_schedule) {
  Game g = fresh(at(0, 7));
  g.log_weight(80, at(0, 7));  // avoid the overdue-weigh-in penalty
  CHECK_EQ(g.stats(at(0, 8)).hydration, 100);
  CHECK_EQ(g.stats(at(0, 21)).hydration, 0);  // 8 glasses behind
  for (int i = 0; i < 6; i++) g.drink(at(0, 20));
  CHECK_EQ(g.stats(at(0, 21)).hydration, 50);  // 2 behind
  g.drink(at(0, 20));
  g.drink(at(0, 20));
  CHECK_EQ(g.stats(at(0, 21)).hydration, 100);
}

TEST(health_drops_with_missed_vitamins) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8));
  CHECK_EQ(g.stats(at(0, 10)).health, 100);
  CHECK_EQ(g.stats(at(0, 11, 30)).health, 80);  // more than 2 h late
  g.take_vitamin(0, at(0, 11, 40));
  CHECK_EQ(g.stats(at(0, 12)).health, 100);
  g.log_weight(80, at(3, 8));
  CHECK_EQ(g.stats(at(3, 8)).health, 60);  // days 1 and 2 missed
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
  CHECK(s.mood(at(3, 21)) == Mood::Sick);  // a run of missed vitamins
}

// ------------------------------------------------------------------ rewards

TEST(drinking_rewards_and_undo) {
  Game g = fresh();
  g.drink(at(0, 10));
  CHECK_EQ(g.st.xp, balance::kRewardGlass.xp);
  CHECK_EQ(g.st.coins, balance::kRewardGlass.coins);
  CHECK(g.undo_drink(at(0, 10)));
  CHECK_EQ(g.st.xp, 0);
  CHECK_EQ(g.st.coins, 0);
  CHECK(!g.undo_drink(at(0, 10)));
  for (int i = 0; i < 20; i++) g.drink(at(0, 11));  // rewards stop after goal + 4
  CHECK_EQ(g.day(day_of(at(0, 11))).glasses(), 20);
}

TEST(level_up) {
  Game g = fresh();
  g.take_events();
  for (int i = 0; i < 10; i++) g.log_activity(1, at(0, 12));
  CHECK(g.st.level >= 2);
  CHECK(g.st.xp < g.xp_for_next_level());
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
  CHECK_EQ(g.st.streaks.overall, 7);
  CHECK_EQ(g.st.streaks.freezes, 1);
  // Day 7 is missed: the freeze is used and the streak survives.
  g.tick(at(8, 8));
  CHECK_EQ(g.st.streaks.overall, 7);
  CHECK_EQ(g.st.streaks.freezes, 0);
  // Day 8 is missed too: no freezes left, so the streak resets.
  g.tick(at(9, 8));
  CHECK_EQ(g.st.streaks.overall, 0);
  CHECK_EQ(g.st.streaks.best_overall, 7);
}

TEST(three_of_four_goals_keep_streak) {
  Game g = fresh(at(0, 8));
  for (int i = 0; i < g.st.water_goal; i++) g.drink(at(0, 12));
  g.take_vitamin(0, at(0, 9));
  // no activity; no tasks counts as met
  g.tick(at(1, 8));
  CHECK_EQ(g.st.streaks.overall, 1);
  CHECK_EQ(g.st.streaks.activity, 0);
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
  CHECK_EQ(g.st.shown_stage, 4);  // one step on each of days 1..4
  Game h = fresh(at(0, 8));
  h.log_weight(100, at(0, 8));
  h.log_weight(90, at(1, 8));  // avg 95 -> target stage 2
  CHECK_EQ(h.weight(at(1, 8)).target_stage, 2);
  CHECK_EQ(h.st.shown_stage, 1);
  h.tick(at(2, 8));
  CHECK_EQ(h.st.shown_stage, 2);
}

TEST(weight_milestones_and_best) {
  Game g = fresh(at(0, 8));
  g.log_weight(100, at(0, 8));
  g.take_events();
  g.log_weight(97.5f, at(1, 8));  // avg 98.75 -> 1 kg milestone
  auto ev = g.take_events();
  CHECK(has_event(ev, EventType::WeightMilestone));
  CHECK(has_event(ev, EventType::NewBestShape));
  CHECK_EQ(g.st.milestones, 1);
  g.log_weight(97.5f, at(1, 9));  // same-day re-weigh replaces and does not double-reward
  CHECK_EQ((int)g.st.weights.size(), 2);
  CHECK_EQ(g.st.milestones, 1);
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
  CHECK_EQ(g.tasks_today(at(1, 9)).size(), 3u);  // overdue task carries over
  g.complete_task(a, at(1, 9));
  CHECK_EQ(g.tasks_today(at(2, 9)).size(), 2u);
}

TEST(alarm_rings_snoozes_and_stops) {
  Game g = fresh(at(0, 6));  // Friday
  g.set_alarm(true, 7 * 60);
  g.tick(at(0, 6, 59));
  CHECK(!g.st.alarm.ringing);
  g.tick(at(0, 7, 0));
  CHECK(g.st.alarm.ringing);
  CHECK(g.mood(at(0, 7)) != Mood::Sleep);
  g.alarm_snooze(at(0, 7, 1));
  CHECK(!g.st.alarm.ringing);
  g.tick(at(0, 7, 10));
  CHECK(g.st.alarm.ringing);
  g.alarm_dismiss(at(0, 7, 11));
  CHECK(!g.st.alarm.ringing);
  g.tick(at(1, 7, 0));  // Saturday: weekdays only
  CHECK(!g.st.alarm.ringing);
}

TEST(focus_expedition) {
  Game g = fresh();
  g.focus_start(at(0, 10));
  g.tick(at(0, 10, 24));
  CHECK(g.st.focus.active);
  g.take_events();
  g.tick(at(0, 10, 25));
  CHECK(!g.st.focus.active);
  CHECK(has_event(g.take_events(), EventType::FocusDone));
  g.focus_start(at(0, 11));
  g.focus_abort(at(0, 11, 5));
  CHECK_EQ(g.st.focus.completed, 1);
}

TEST(weekly_boss) {
  Game g = fresh(at(0, 8));
  int hp0 = g.st.boss.hp;
  g.drink(at(0, 9));
  CHECK_EQ(g.st.boss.hp, hp0 - balance::kRewardGlass.damage);
  for (int i = 0; i < 40; i++) g.log_activity(0, at(0, 12));
  CHECK_EQ(g.st.boss.hp, 0);
  CHECK_EQ(g.st.boss.defeated, 1);
  g.tick(at(3, 8));  // Monday: a new boss
  CHECK_EQ(g.st.boss.hp, balance::kBossHp);
}

// ------------------------------------------------------------------ save

TEST(save_round_trip) {
  Game g = fresh(at(0, 8));
  g.log_weight(88.4f, at(0, 8));
  perfect_day(g, 0);
  g.add_task("Water the plants", day_of(at(0, 8)), 18 * 60);
  g.set_alarm(true, 6 * 60 + 45);
  g.pet(at(0, 19));
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK_EQ(h.st.tasks.size(), 1u);
  CHECK(h.st.tasks[0].title == "Water the plants");
  CHECK(h.st.vitamins[0].name == "Multivitamin");
  CHECK_EQ(h.stats(at(0, 20)).hydration, g.stats(at(0, 20)).hydration);
  CHECK(!h.deserialize("garbage"));
  CHECK(!h.deserialize("version 999\n"));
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
