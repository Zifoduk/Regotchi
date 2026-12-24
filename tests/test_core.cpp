// Unit tests for the game rules. Run: ctest --test-dir build  (or ./build/core_tests)
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "game/balance.hpp"
#include "game/features/task_parse.hpp"
#include "game/game.hpp"
#include "hal/audio_mixer.hpp"
#include "hal/card_folder.hpp"
#include "hal/ed25519.hpp"
#include "hal/release_notes.hpp"
#include "hal/screen_turn.hpp"
#include "hal/sha512.hpp"
#include "hal/update_download.hpp"
#include "hal/update_package.hpp"
#include "hal/voice_request.hpp"
#include "save_store.hpp"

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

// A new game. Its trophies are already won (on day 0), so the tests that count a reward exactly see only that
// reward; trophy tests use fresh_with_trophies().
static Game fresh(Time now = at(0, 9)) {
  Game g;
  g.new_game(now);
  for (int i = 0; i < kTrophyCount; i++) g.state.trophy_day[i] = 0;
  return g;
}

static Game fresh_with_trophies(Time now = at(0, 9)) {
  Game g;
  g.new_game(now);
  return g;
}

// Time an activity: start at hour:00 and finish `minutes` later.
static int move(Game& g, int d, int hour, int minutes, int type = 0) {
  g.activity_start(type, at(d, hour));
  return g.activity_finish(at(d, hour) + minutes * kMinute);
}

// Do every daily goal on a given day (the tasks goal needs a task done).
static void perfect_day(Game& g, int d) {
  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(d, 10 + i % 8));
  g.take_vitamin(0, at(d, 9, 30));
  g.complete_task(g.add_task("Tidy the desk", day_of(at(d, 12)), -1), at(d, 17));
  move(g, d, 18, 30);
}

// For tests that count one source's pay exactly: today's quests become ones these tests never do, and an open task
// keeps the list from being cleared.
int quest_kind_named(const char* text);
static void only_tasks_pay(Game& g, int d) {
  const char* kNever[] = {"Log your weight", "Take vitamins before 10:00", "Move for 60 minutes"};
  for (int slot = 0; slot < 3; slot++) g.state.days[d].quest_swap[slot] = quest_kind_named(kNever[slot]);
  g.add_task("Not today", d, -1);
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

TEST(cat_report_says_how_to_get_well) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8));
  CatReport report = g.cat_report(at(4, 8)); // the 09:00 dose missed on days 0 to 3
  CHECK(report.mood == Mood::Sick);
  CHECK_EQ(report.missed_doses, 4);
  CHECK_EQ(report.missed_days, 4);
  CHECK_EQ(report.late_today, 0);
  CHECK_EQ(report.days_to_well, 4); // day 0 stops counting on day 8
  CHECK_EQ(report.days_to_full, 7); // day 3 stops counting on day 11
  CHECK_EQ(g.cat_report(at(4, 11, 30)).late_today, 1);

  // Do what it says: every dose for 4 days, and the cat is well on day 8.
  for (int d = 4; d < 8; d++) g.take_vitamin(0, at(d, 9));
  g.log_weight(80, at(7, 8)); // keep the weigh-in from falling due
  CHECK(g.mood(at(8, 8)) != Mood::Sick);
  CHECK_EQ(g.stats(at(8, 8)).health, balance::kSickHealth);
  for (int d = 8; d < 11; d++) g.take_vitamin(0, at(d, 9));
  CHECK_EQ(g.stats(at(11, 8)).health, 100);
}

TEST(cat_report_counts_what_is_left_today) {
  Game g = fresh(at(0, 7));
  g.log_weight(80, at(0, 7));
  for (int i = 0; i < 3; i++) g.drink(at(0, 9));
  CatReport report = g.cat_report(at(0, 21));
  CHECK_EQ(report.glasses, 3);
  CHECK_EQ(report.glasses_behind, g.state.water_goal - 3);
  move(g, 0, 18, 10);
  CHECK_EQ(g.cat_report(at(0, 21)).minutes_to_full, g.state.activity_goal - 10);
  g.pet(at(0, 21));
  report = g.cat_report(at(0, 21));
  CHECK_EQ(report.pets, 1);
  CHECK_EQ(report.pets_wanted, balance::kMoodMaxAffection / balance::kMoodPerPet);
}

// ------------------------------------------------------------------ rewards

TEST(drinking_rewards_and_undo) {
  Game g = fresh();
  g.drink(at(0, 10));
  CHECK_EQ(g.xp_in_level(), balance::kRewardGlass.xp);
  CHECK_EQ(g.state.wallet.coins, balance::kRewardGlass.coins);
  CHECK(g.undo_drink(at(0, 10)));
  CHECK_EQ(g.xp_in_level(), 0);
  CHECK_EQ(g.state.wallet.coins, 0);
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
  CHECK(g.level() >= 2);
  CHECK(g.xp_in_level() < g.xp_for_next_level());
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
  // Every easy and medium quest except "finish 2 tasks" and "before noon" is now done
  for (auto& q : g.quests(at(0, 20)))
    if (q.kind != 5 && q.kind != 0 && q.tier < 2) CHECK(q.done);
  for (int slot = 0; slot < 3; slot++) CHECK_EQ(g.quests(at(0, 20))[slot].tier, slot); // easy, medium, hard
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
  g.complete_task(g.add_task("Call the bank", day_of(at(0, 9)), -1), at(0, 10));
  // no activity
  g.tick(at(1, 8));
  CHECK_EQ(g.state.streaks.overall, 1);
  CHECK_EQ(g.state.streaks.activity, 0);
}

// ------------------------------------------------------------------ daily ceremonies

TEST(ceremony_follows_the_time_of_day) {
  Game g = fresh(at(0, 8));                      // Friday
  CHECK(g.ceremony(at(0, 5)) == Ceremony::None); // too early for the morning card
  CHECK(g.ceremony(at(0, 7)) == Ceremony::Morning);
  CHECK(g.ceremony(at(0, 20, 59)) == Ceremony::Morning);
  CHECK(g.ceremony(at(0, 21)) == Ceremony::Evening);
  CHECK(g.ceremony(at(1, 1)) == Ceremony::Evening);  // 01:00 still belongs to Friday
  CHECK(g.ceremony(at(1, 4)) == Ceremony::None);     // Saturday has begun
  CHECK(g.ceremony(at(2, 12)) == Ceremony::Morning); // Sunday morning
  CHECK(g.ceremony(at(2, 21)) == Ceremony::Report);  // Sunday evening: the week's report card
  CHECK(g.ceremony(at(3, 3)) == Ceremony::Report);   // 03:00 Monday is still Sunday's game day
}

TEST(recap_time_runs_from_wrap_up_to_day_end) {
  Game g = fresh(at(0, 8)); // Friday
  CHECK(!g.recap_time(at(0, 20, 59)));
  CHECK(g.recap_time(at(0, 21))); // the wrap-up
  CHECK(g.recap_time(at(1, 3)));  // 03:00 still belongs to Friday
  CHECK(!g.recap_time(at(1, 4))); // Saturday has begun
  CHECK(g.recap_time(at(2, 22))); // Sunday: the report card
}

TEST(day_summary_counts_goals_quests_and_coins) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 12));
  DaySummary empty = g.day_summary(d);
  CHECK_EQ(empty.goals_met, 0); // an empty task list doesn't meet the tasks goal
  CHECK(!empty.tasks && !empty.water && !empty.streak_day);
  CHECK_EQ(empty.quests, 3);

  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(0, 10 + i % 8));
  g.take_vitamin(0, at(0, 9, 30));
  g.complete_task(g.add_task("Call the bank", d, -1), at(0, 11));
  DaySummary three = g.day_summary(d);
  CHECK_EQ(three.goals_met, 3);
  CHECK(three.water && three.vitamins && !three.activity);
  CHECK(three.streak_day && !three.perfect);
  CHECK_EQ(three.coins, g.day(d).coins);
  CHECK(three.coins > 0);

  move(g, 0, 18, 30);
  DaySummary perfect = g.day_summary(d);
  CHECK(perfect.perfect);
  CHECK_EQ(perfect.goals_met, 4);
  CHECK_EQ(g.daily_goals_met(d), 4);
  int quests_done = 0;
  for (const Quest& quest : g.quests(at(0, 20)))
    if (quest.done) quests_done++;
  CHECK_EQ(perfect.quests_done, quests_done);
}

TEST(week_report_grades_the_week) {
  // Adopted on Monday: four perfect days, then three days with nothing done (an empty task list isn't a goal met).
  Game g = fresh(at(3, 8));
  for (int d = 3; d < 7; d++) perfect_day(g, d);
  g.tick(at(9, 20));
  WeekReport report = g.week_report(day_of(at(9, 20)));
  CHECK_EQ(report.days, 7);
  CHECK_EQ(report.goals_possible, 28);
  CHECK_EQ(report.goals_met, 4 * 4);
  CHECK_EQ(report.perfect_days, 4);
  CHECK_EQ(report.grade, 'C'); // 16 of 28 is 57 %
  CHECK(report.coins > 0);
  CHECK(std::string(report.boss) == boss_name(week_of_day(day_of(at(9, 20)))));
  CHECK_EQ(report.boss_hp, g.state.boss.hp);
  CHECK(report.boss_defeated == (g.state.boss.hp == 0));

  // Every day perfect: an A, and the boss is beaten.
  Game best = fresh(at(3, 8));
  for (int d = 3; d < 10; d++) perfect_day(best, d);
  WeekReport top = best.week_report(day_of(at(9, 20)));
  CHECK_EQ(top.grade, 'A');
  CHECK(top.boss_defeated);
  CHECK_EQ(top.boss_hp, 0);

  // Adopted on Wednesday: Monday and Tuesday don't count against you.
  Game late = fresh(at(5, 8));
  CHECK_EQ(late.week_report(day_of(at(9, 20))).days, 5);
  CHECK_EQ(late.week_report(day_of(at(5, 20))).days, 1);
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

TEST(done_tasks_stay_at_the_top) {
  Game g = fresh();
  int d = day_of(at(0, 9));
  int early = g.add_task("Early", d, 10 * 60);
  int late = g.add_task("Late", d, 18 * 60);
  int untimed = g.add_task("Any time", d, -1);
  g.complete_task(late, at(0, 9));
  std::vector<const Task*> list = g.tasks_today(at(0, 9));
  CHECK_EQ(list.size(), 3u);
  CHECK_EQ(list[0]->id, late); // done first
  CHECK_EQ(list[1]->id, early);
  CHECK_EQ(list[2]->id, untimed);
  g.undo_task(late, at(0, 9)); // undone: back in time order
  CHECK_EQ(g.tasks_today(at(0, 9))[1]->id, late);
  int soon = g.add_task("Soon", d, 9 * 60 + 50); // 5 minutes past at 9:55: not late yet
  int yesterday = g.add_task("From yesterday", d - 1, 20 * 60);
  g.complete_task(untimed, at(0, 9, 55));
  list = g.tasks_today(at(0, 9, 55)); // done, then late (by group, not time), then the rest
  CHECK_EQ(list.size(), 5u);
  CHECK_EQ(list[0]->id, untimed);
  CHECK_EQ(list[1]->id, yesterday);
  CHECK_EQ(list[2]->id, soon);
  CHECK_EQ(list[3]->id, early);
  CHECK_EQ(list[4]->id, late);
}

TEST(cat_is_happy_when_the_task_list_is_cleared) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8)); // no weigh-in owed, no reminder ignored before 9:00
  int d = day_of(at(0, 8));
  CHECK(!g.tasks_cleared(at(0, 8))); // no tasks: nothing to clear
  int a = g.add_task("Call mum", d, -1);
  int b = g.add_task("Buy cat food", -1, -1);
  g.complete_task(a, at(0, 8, 10));
  CHECK(!g.tasks_cleared(at(0, 8, 10)));
  CHECK(g.mood(at(0, 8, 10)) != Mood::Happy);
  g.complete_task(b, at(0, 8, 20));
  CHECK(g.tasks_cleared(at(0, 8, 20)));
  CHECK(g.mood(at(0, 8, 20)) == Mood::Happy);
  g.undo_task(b, at(0, 8, 30));
  CHECK(!g.tasks_cleared(at(0, 8, 30)));
  g.complete_task(b, at(0, 8, 40));
  CHECK(!g.tasks_cleared(at(1, 8))); // a new day: yesterday's done tasks are off the list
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

TEST(alarm_near_covers_the_lead_the_ringing_and_the_snooze) {
  Game g = fresh(at(0, 6)); // Friday
  const Time lead = 5 * kMinute;
  CHECK(!g.alarm_near(at(0, 6, 58), lead)); // no alarm set
  g.set_alarm(true, 7 * 60);
  CHECK(!g.alarm_near(at(0, 6, 54), lead));
  CHECK(g.alarm_near(at(0, 6, 55), lead));
  g.tick(at(0, 7, 0));
  CHECK(g.alarm_near(at(0, 7, 0), lead)); // ringing
  g.alarm_snooze(at(0, 7, 1));
  CHECK(g.alarm_near(at(0, 7, 2), lead)); // snoozing
  g.alarm_dismiss(at(0, 7, 3));
  CHECK(!g.alarm_near(at(0, 7, 4), lead));  // rang today: not again
  CHECK(!g.alarm_near(at(1, 6, 58), lead)); // Saturday: weekdays only
  g.set_alarm(true, 0);                     // midnight
  g.set_alarm_days(0x7F);
  CHECK(g.alarm_near(at(1, 23, 57), lead)); // late on Saturday, for Sunday's 00:00
  g.set_alarm(false, 0);
  CHECK(!g.alarm_near(at(1, 23, 57), lead));
}

static const Event* last_event(const std::vector<Event>& events, EventType type) {
  const Event* found = nullptr;
  for (const Event& event : events)
    if (event.type == type) found = &event;
  return found;
}

TEST(focus_expedition) {
  Game g = fresh();
  g.focus_start(at(0, 9)); // what face down used to do: a trip with no exercise is called off
  g.tick(at(0, 9, 1));
  CHECK(!g.state.focus.active);

  const int walk = 0; // checkpoints every 15 minutes; the treasure at 25 (the default trip)
  g.activity_start(walk, at(0, 10));
  CHECK(g.state.focus.active);
  CHECK_EQ(g.checkpoint_count(), 1);
  g.activity_pause(at(0, 10, 10)); // the trip clock stops while paused
  g.tick(at(0, 10, 30));
  CHECK_EQ(g.focus_seconds_left(at(0, 10, 30)), 15 * 60);
  g.activity_resume(at(0, 10, 30));
  g.take_events();
  g.tick(at(0, 10, 35)); // 15 minutes of walking: the first checkpoint
  const std::vector<Event> first = g.take_events();
  const Event* checkpoint = last_event(first, EventType::Checkpoint);
  CHECK(checkpoint != nullptr);
  if (checkpoint) CHECK(checkpoint->text == "Park gate reached");

  g.tick(at(0, 10, 45)); // 25 minutes: the treasure and a souvenir; the trip goes on
  std::vector<Event> events = g.take_events();
  CHECK(has_event(events, EventType::FocusDone));
  CHECK(has_event(events, EventType::SouvenirFound));
  CHECK(g.state.focus.active);
  CHECK(g.state.focus.report.treasure);
  CHECK_EQ(g.state.focus.report.souvenir, 0);
  CHECK_EQ(g.souvenirs_found(walk), 1);
  CHECK(g.state.trip_unread == TripKind::None); // not home yet
  CHECK(g.trail_next(at(0, 10, 45)).name == "Extra mile 1");

  g.tick(at(0, 11, 0)); // 15 more minutes: an extra mile
  CHECK(has_event(g.take_events(), EventType::ExtraMile));
  CHECK_EQ(g.state.focus.report.extra_miles, 1);

  g.activity_finish(at(0, 11, 1)); // home with all of it
  CHECK(!g.state.focus.active);
  CHECK(g.state.trip_unread == TripKind::Exercise);
  CHECK(!g.state.focus.report.failed);
  CHECK_EQ(g.state.focus.report.coins,
           balance::kRewardCheckpoint.coins + balance::kRewardFocus.coins + balance::kRewardExtraMile.coins);
  CHECK_EQ(g.state.best_minutes[walk], 41); // the longest walk so far
  g.dismiss_trip_report();
  CHECK(g.state.trip_unread == TripKind::None);

  g.activity_start(walk, at(0, 12)); // stopping before the treasure cuts the trip short
  g.activity_finish(at(0, 12, 5));
  CHECK(has_event(g.take_events(), EventType::FocusFailed));
  CHECK(g.state.focus.report.failed);
  CHECK_EQ(g.state.focus.completed, 1);
}

// ------------------------------------------------------------------ focus sessions (pomodoro)

TEST(pomodoro_rounds_and_breaks) {
  Game g = fresh();
  g.set_pomodoro_focus(25);
  g.set_pomodoro_break(5);
  g.set_pomodoro_long_break(15);
  g.set_pomodoro_long_break_every(2);
  g.set_pomodoro_rounds(3);
  g.take_events();
  Time start = at(0, 10);
  g.pomodoro_start(start);
  CHECK(g.pomodoro_busy());
  CHECK_EQ(g.state.pomodoro.round, 1);
  CHECK_EQ(g.pomodoro_seconds_left(start + 60), 24 * 60);
  CHECK(has_event(g.take_events(), EventType::PomodoroFocusStarted));

  Time t = start + 25 * kMinute; // round 1 over: a short break
  g.tick(t);
  CHECK(g.state.pomodoro.phase == PomodoroPhase::Break);
  CHECK(!g.pomodoro_busy());
  CHECK_EQ(g.pomodoro_seconds_left(t), 5 * 60);
  std::vector<Event> events = g.take_events();
  CHECK(has_event(events, EventType::PomodoroFocusDone));
  CHECK(has_event(events, EventType::PomodoroBreakStarted));
  CHECK_EQ(g.day(day_of(t)).pomodoro_rounds, 1);
  CHECK_EQ(g.day(day_of(t)).pomodoro_minutes, 25);

  t += 5 * kMinute; // back to focus, round 2
  g.tick(t);
  CHECK(g.pomodoro_busy());
  CHECK_EQ(g.state.pomodoro.round, 2);
  t += 25 * kMinute; // round 2 over: every 2nd break is the long one
  g.tick(t);
  CHECK_EQ(g.pomodoro_seconds_left(t), 15 * 60);
  g.pomodoro_skip(t + 60);
  CHECK_EQ(g.state.pomodoro.round, 3);
  g.take_events();
  g.tick(t + 60 + 25 * kMinute); // the last round: the session ends, no break after it
  CHECK(g.state.pomodoro.phase == PomodoroPhase::Off);
  CHECK(has_event(g.take_events(), EventType::PomodoroSessionDone));
  CHECK_EQ(g.day(day_of(t)).pomodoro_rounds, 3);
}

TEST(pomodoro_without_breaks_and_pauses) {
  Game g = fresh();
  g.set_pomodoro_focus(20);
  g.set_pomodoro_break(0);
  g.set_pomodoro_long_break(0);
  g.set_pomodoro_rounds(0); // until stopped
  Time t = at(0, 10);
  g.pomodoro_start(t);
  g.pomodoro_pause(t + 5 * kMinute);
  CHECK_EQ(g.pomodoro_seconds_left(t + 30 * kMinute), 15 * 60); // the clock stands still while paused
  g.tick(t + 30 * kMinute);
  CHECK_EQ(g.state.pomodoro.round, 1);
  g.pomodoro_resume(t + 10 * kMinute);
  g.tick(t + 25 * kMinute); // 20 minutes of focus done: straight into round 2, still busy
  CHECK(g.pomodoro_busy());
  CHECK_EQ(g.state.pomodoro.round, 2);
  g.tick(t + 45 * kMinute);
  CHECK_EQ(g.state.pomodoro.round, 3);
  g.pomodoro_stop(t + 50 * kMinute); // stopped: the round running doesn't count
  CHECK(g.state.pomodoro.phase == PomodoroPhase::Off);
  CHECK_EQ(g.day(day_of(t)).pomodoro_rounds, 2);
  CHECK_EQ(g.pomodoro_seconds_left(t + 50 * kMinute), 0);
}

TEST(pomodoro_settings_are_clamped) {
  Game g = fresh();
  g.set_pomodoro_focus(1);
  CHECK_EQ(g.state.pomodoro.focus_minutes, balance::kPomodoroFocusMinSetting);
  g.set_pomodoro_break(-5);
  CHECK_EQ(g.state.pomodoro.break_minutes, 0);
  g.set_pomodoro_long_break(999);
  CHECK_EQ(g.state.pomodoro.long_break_minutes, balance::kPomodoroLongBreakMaxSetting);
  g.set_pomodoro_long_break_every(0);
  CHECK_EQ(g.state.pomodoro.long_break_every, balance::kPomodoroLongBreakEveryMin);
  g.set_pomodoro_rounds(-1);
  CHECK_EQ(g.state.pomodoro.rounds, 0);
}

TEST(pomodoro_tasks_are_main_tasks) {
  Game g = fresh();
  int d = day_of(at(0, 9));
  int write = g.add_task("Write report", d, -1);
  int call = g.add_task("Call supplier", d, -1);
  int other = g.add_task("Water the plants", d, -1);
  CHECK_EQ(g.pomodoro_candidates(at(0, 9)).size(), 3u);

  g.pomodoro_set_task(write, 0);                  // the whole session
  g.pomodoro_set_task(call, 1);                   // round 1 only
  CHECK_EQ(g.pomodoro_tasks().size(), 2u);        // the plants are not picked, so not shown
  CHECK_EQ(g.pomodoro_tasks()[0].task->id, call); // this round's first
  CHECK_EQ(g.pomodoro_task_round(other), -1);

  g.pomodoro_start(at(0, 10));
  g.complete_task(call, at(0, 10, 10)); // ticked off in the session: done on the main list too
  CHECK_EQ(g.day(d).tasks_done, 1);
  CHECK(g.pomodoro_tasks().back().task->id == call); // done ones go last

  g.pomodoro_set_task(other, 2); // waits for round 2
  CHECK_EQ(g.pomodoro_tasks().size(), 2u);
  g.tick(at(0, 10, 25)); // a break: "this round" is now round 2
  CHECK_EQ(g.pomodoro_planning_round(), 2);
  CHECK_EQ(g.pomodoro_tasks().size(), 3u);

  g.pomodoro_stop(at(0, 10, 27)); // done tasks leave the session; open ones stay for the next one
  CHECK_EQ(g.state.pomodoro.tasks.size(), 2u);
  CHECK_EQ(g.pomodoro_task_round(other), 0);
  CHECK_EQ(g.pomodoro_task_round(call), -1);
  g.pomodoro_set_task(call, 0); // a done task can't join
  CHECK_EQ(g.pomodoro_task_round(call), -1);
  g.pomodoro_set_task(write, -1);
  CHECK_EQ(g.state.pomodoro.tasks.size(), 1u);
}

TEST(pomodoro_saves_and_old_saves_load) {
  Game g = fresh();
  int id = g.add_task("Write report", day_of(at(0, 9)), -1);
  g.set_pomodoro_break(0);
  g.set_pomodoro_rounds(6);
  g.pomodoro_set_task(id, 1);
  g.pomodoro_start(at(0, 10));
  g.pomodoro_pause(at(0, 10, 5));
  g.tick(at(0, 10, 5));
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK(h.serialize() == g.serialize());
  CHECK(h.pomodoro_busy());
  CHECK_EQ(h.pomodoro_seconds_left(at(0, 11)), 20 * 60);
  CHECK_EQ(h.state.pomodoro.break_minutes, 0);
  CHECK_EQ(h.state.pomodoro.rounds, 6);
  CHECK_EQ(h.pomodoro_task_round(id), 1);

  // An older save has no pomodoro lines: the defaults, and no session running.
  std::string text = g.serialize();
  std::string old;
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);)
    if (line.rfind("pomodoro", 0) != 0) old += line + "\n";
  Game o;
  CHECK(o.deserialize(old));
  CHECK(o.state.pomodoro.phase == PomodoroPhase::Off);
  CHECK_EQ(o.state.pomodoro.focus_minutes, balance::kPomodoroFocusMin);
  CHECK(o.state.pomodoro.tasks.empty());

  // A save from before Continue has no session length on its pomodoro line: the Rounds setting.
  std::string no_length;
  std::istringstream again(text);
  for (std::string line; std::getline(again, line);) {
    if (line.rfind("pomodoro ", 0) == 0) line = line.substr(0, line.rfind(' '));
    no_length += line + "\n";
  }
  Game n;
  CHECK(n.deserialize(no_length));
  CHECK(n.pomodoro_busy());
  CHECK_EQ(n.state.pomodoro.session_rounds, 6);
}

TEST(pomodoro_skip) {
  Game g = fresh();
  g.set_pomodoro_focus(25);
  g.set_pomodoro_break(5);
  g.set_pomodoro_long_break(0);
  g.set_pomodoro_rounds(2);
  Time t = at(0, 10);
  g.pomodoro_start(t);
  g.pomodoro_pause(t + 5 * kMinute);
  g.pomodoro_resume(t + 8 * kMinute);
  g.take_events();
  g.pomodoro_skip(t + 18 * kMinute); // to the break: the round counts, for the 15 minutes it ran
  CHECK(g.state.pomodoro.phase == PomodoroPhase::Break);
  CHECK(has_event(g.take_events(), EventType::PomodoroFocusDone));
  CHECK_EQ(g.day(day_of(t)).pomodoro_rounds, 1);
  CHECK_EQ(g.day(day_of(t)).pomodoro_minutes, 15);
  g.pomodoro_skip(t + 19 * kMinute); // the break: on to round 2
  CHECK(g.pomodoro_busy());
  CHECK_EQ(g.state.pomodoro.round, 2);
  CHECK(!g.pomodoro_can_skip()); // the last round can only be stopped
  g.pomodoro_skip(t + 20 * kMinute);
  CHECK(g.pomodoro_busy());
  CHECK_EQ(g.day(day_of(t)).pomodoro_rounds, 1);
}

TEST(pomodoro_expedition_bonuses) {
  Game g = fresh();
  g.set_pomodoro_focus(25);
  g.set_pomodoro_break(5);
  g.set_pomodoro_long_break(0);
  g.set_pomodoro_rounds(3);
  int d = day_of(at(0, 10));
  only_tasks_pay(g, d);
  int a = g.add_task("Write report", d, -1);
  int b = g.add_task("Email Sam", d, -1);
  int other = g.add_task("Not in the session", d, -1);
  g.pomodoro_set_task(a, 0);
  g.pomodoro_set_task(b, 0);
  g.pomodoro_start(at(0, 10));
  const TripReport& report = g.state.pomodoro.report;

  g.take_events();
  g.complete_task(a, at(0, 10, 5)); // a session task in a focus round: a bonus
  CHECK(has_event(g.take_events(), EventType::PomodoroTaskBonus));
  g.complete_task(other, at(0, 10, 6)); // not in the session: no bonus
  CHECK(!has_event(g.take_events(), EventType::PomodoroTaskBonus));
  CHECK_EQ(report.tasks, 1);

  g.tick(at(0, 10, 25)); // round 1 run to the end: the round bonus
  CHECK(has_event(g.take_events(), EventType::PomodoroRoundBonus));
  CHECK_EQ(report.rounds, 1);
  CHECK_EQ(report.coins, balance::kRewardPomodoroTask.coins + balance::kRewardPomodoroRound.coins);

  g.complete_task(b, at(0, 10, 26)); // in the break, not from the check-in: nothing
  CHECK_EQ(report.tasks, 1);
  g.undo_task(b, at(0, 10, 26));
  g.pomodoro_check_in_task(b, at(0, 10, 27)); // the check-in counts it for round 1
  CHECK_EQ(report.tasks, 2);

  int coins = g.state.wallet.coins;
  g.undo_task(a, at(0, 10, 28)); // undoing takes the bonus back exactly
  CHECK_EQ(report.tasks, 1);
  CHECK_EQ(g.state.wallet.coins, coins - balance::kRewardTask.coins - balance::kRewardPomodoroTask.coins);

  g.tick(at(0, 10, 30)); // round 2
  CHECK(g.pomodoro_busy());
  g.take_events();
  g.pomodoro_skip(at(0, 10, 40)); // skipping a focus round: every bonus gone, and a penalty
  CHECK(has_event(g.take_events(), EventType::PomodoroSkipped));
  CHECK_EQ(report.xp, 0);
  CHECK_EQ(report.coins, 0);
  CHECK_EQ(report.skips, 1);
  CHECK_EQ(report.lost_xp, balance::kPomodoroSkipPenalty.xp);
  CHECK_EQ(report.lost_coins, balance::kPomodoroSkipPenalty.coins);
  CHECK(g.state.pomodoro.bonus_task_ids.empty());
  g.state.wallet.coins = 500; // coins never go below 0: give it some, so the next check sees the whole change
  coins = g.state.wallet.coins;
  g.undo_task(b, at(0, 10, 41)); // its bonus was already taken back
  CHECK_EQ(g.state.wallet.coins, coins - balance::kRewardTask.coins);

  g.pomodoro_skip(at(0, 10, 42)); // skipping a break costs nothing
  CHECK_EQ(report.skips, 1);
  CHECK(g.pomodoro_busy());
  CHECK_EQ(g.state.pomodoro.round, 3);

  g.tick(at(0, 11, 7)); // the last round: the session ends and the cat comes home
  CHECK(g.state.pomodoro.phase == PomodoroPhase::Off);
  CHECK_EQ(report.rounds, 2);
  CHECK(g.state.trip_unread == TripKind::Focus);
  CHECK(has_event(g.take_events(), EventType::TripDone));

  Game loaded = fresh();
  CHECK(loaded.deserialize(g.serialize())); // the report and its card survive a restart
  CHECK(loaded.state.trip_unread == TripKind::Focus);
  CHECK_EQ(loaded.state.pomodoro.report.coins, report.coins);
  CHECK_EQ(loaded.state.pomodoro.report.lost_coins, report.lost_coins);
  CHECK_EQ(loaded.state.pomodoro.report.skips, 1);
}

TEST(pomodoro_bonuses_need_long_rounds) {
  Game g = fresh();
  g.set_pomodoro_focus(balance::kPomodoroBonusMinMinutes - 5);
  g.set_pomodoro_rounds(1);
  int a = g.add_task("Short", day_of(at(0, 10)), -1);
  g.pomodoro_set_task(a, 0);
  CHECK(!g.pomodoro_bonus_on());
  g.pomodoro_start(at(0, 10));
  g.complete_task(a, at(0, 10, 2));
  g.tick(at(0, 10, 10));
  CHECK_EQ(g.state.pomodoro.report.tasks, 0);
  CHECK_EQ(g.state.pomodoro.report.rounds, 0);
  CHECK_EQ(g.state.pomodoro.report.coins, 0);
}

TEST(pomodoro_continue) {
  Game g = fresh();
  g.set_pomodoro_focus(25);
  g.set_pomodoro_break(5);
  g.set_pomodoro_long_break(0);
  g.set_pomodoro_rounds(2);
  CHECK(!g.pomodoro_can_continue()); // nothing has run yet
  Time t = at(0, 10);
  g.pomodoro_start(t);
  g.tick(t + 25 * kMinute); // round 1 done: one more round makes it 3
  g.pomodoro_continue(1, t + 26 * kMinute);
  CHECK_EQ(g.state.pomodoro.session_rounds, 3);
  CHECK(g.state.pomodoro.phase == PomodoroPhase::Break); // the break carries on
  CHECK_EQ(g.state.pomodoro.rounds, 2);                  // the setting stays as it was
  g.tick(t + 30 * kMinute);
  g.tick(t + 55 * kMinute);
  g.tick(t + 60 * kMinute);
  g.tick(t + 85 * kMinute); // round 3, the last
  CHECK(g.state.pomodoro.phase == PomodoroPhase::Off);
  CHECK_EQ(g.day(day_of(t)).pomodoro_rounds, 3);
  g.pomodoro_continue(2, t + 86 * kMinute); // after the end: two more, starting now with round 4
  CHECK(g.pomodoro_busy());
  CHECK_EQ(g.state.pomodoro.round, 4);
  CHECK_EQ(g.state.pomodoro.session_rounds, 5);
  g.pomodoro_continue(99, t + 87 * kMinute);
  CHECK_EQ(g.state.pomodoro.session_rounds, balance::kPomodoroSessionRoundsMax);
  g.pomodoro_stop(t + 88 * kMinute);
  g.pomodoro_start(t + 90 * kMinute); // a new session starts from round 1 and the setting
  CHECK_EQ(g.state.pomodoro.round, 1);
  CHECK_EQ(g.state.pomodoro.session_rounds, 2);

  Game endless = fresh();
  endless.set_pomodoro_rounds(0);
  endless.pomodoro_start(t);
  endless.tick(t + 25 * kMinute);
  CHECK(!endless.pomodoro_can_continue()); // no end to add rounds to
}

TEST(expedition_themes_bests_and_souvenirs) {
  Game g = fresh();
  const int weights = 1; // checkpoints every 10 minutes: at 10 and 20, the treasure at 25
  g.state.best_minutes[weights] = 12;
  g.activity_start(weights, at(0, 10));
  CHECK_EQ(g.checkpoint_count(), 2);
  g.take_events();
  g.tick(at(0, 10, 10));
  const std::vector<Event> first = g.take_events();
  const Event* checkpoint = last_event(first, EventType::Checkpoint);
  CHECK(checkpoint != nullptr);
  if (checkpoint) CHECK(checkpoint->text == "Dumbbell imp beaten");
  g.tick(at(0, 10, 13)); // longer than the best weights session
  CHECK(has_event(g.take_events(), EventType::PersonalBest));
  CHECK(g.state.focus.report.best);
  g.tick(at(0, 10, 26));
  CHECK(g.state.focus.report.treasure);
  CHECK_EQ(g.state.focus.report.checkpoints, 2);
  CHECK_EQ(g.souvenirs_found(weights), 1);

  // Discarding takes back everything the trip earned, its souvenir too.
  g.state.wallet.coins = 500;
  int xp = g.xp_in_level(), level = g.level();
  int earned_coins = g.state.focus.report.coins, earned_xp = g.state.focus.report.xp;
  g.activity_pause(at(0, 10, 26));
  g.activity_discard(at(0, 10, 27));
  CHECK_EQ(g.state.wallet.coins, 500 - earned_coins);
  if (g.level() == level) CHECK_EQ(g.xp_in_level(), xp - earned_xp);
  CHECK_EQ(g.souvenirs_found(weights), 0);
  CHECK_EQ(g.state.best_minutes[weights], 12); // a discarded session sets no record

  // With every souvenir of the theme found, the treasure brings none, and no coins instead.
  const int dance = 2;
  g.state.souvenirs[dance] = (1u << balance::kSouvenirsPerTheme) - 1;
  g.set_focus_minutes(10);
  g.activity_start(dance, at(0, 12));
  g.take_events();
  g.tick(at(0, 12, 10));
  const std::vector<Event> treasure = g.take_events();
  CHECK(last_event(treasure, EventType::SouvenirFound) == nullptr);
  CHECK(has_event(treasure, EventType::FocusDone));
  CHECK_EQ(g.state.focus.report.souvenir, -1);

  Game loaded = fresh(); // the records survive a restart
  CHECK(loaded.deserialize(g.serialize()));
  CHECK_EQ(loaded.state.best_minutes[weights], 12);
  CHECK_EQ(loaded.souvenirs_found(dance), balance::kSouvenirsPerTheme);
  CHECK(loaded.state.focus.report.treasure);
  CHECK_EQ(loaded.state.focus.type, dance);
}

TEST(weekly_boss) {
  Game g = fresh(at(0, 8));
  int hp0 = g.state.boss.hp;
  g.drink(at(0, 9));
  CHECK_EQ(g.state.boss.hp, hp0 - balance::kRewardGlass.damage);
  for (int h = 10; h < 20; h++) move(g, 0, h, 59);
  CHECK_EQ(g.state.boss.hp, 0);
  CHECK_EQ(g.state.boss.defeated, 1);
  int damage = g.state.boss.damage; // all the week's damage, also after the K.O.
  CHECK(damage > hp0);
  g.tick(at(3, 8)); // Monday: a new boss, one tier up, from the damage done last week
  CHECK_EQ(g.state.boss.tier, 2);
  CHECK_EQ(g.state.boss.past_damage[0], damage);
  int hp = std::max(balance::kBossMinHp, damage * balance::kBossHpPercent / 100);
  CHECK_EQ(g.state.boss.max_hp, hp * (100 + balance::kBossTierPercent) / 100);
  CHECK_EQ(g.state.boss.hp, g.state.boss.max_hp);
}

static const Event* find_event(const std::vector<Event>& events, EventType type) {
  for (const Event& event : events)
    if (event.type == type) return &event;
  return nullptr;
}

TEST(boss_hits_and_loot) {
  Game g = fresh(at(0, 8));
  g.take_events();
  g.drink(at(0, 9));
  const std::vector<Event> events = g.take_events();
  const Event* hit = find_event(events, EventType::BossHit);
  CHECK(hit != nullptr);
  if (hit) CHECK_EQ(hit->value, balance::kRewardGlass.damage);

  for (int h = 10; h < 20; h++) move(g, 0, h, 59);
  CHECK_EQ(g.state.boss.hp, 0);
  const std::vector<Event> after = g.take_events();
  const Event* loot = find_event(after, EventType::BossLoot);
  CHECK(loot != nullptr);
  if (loot) {
    CHECK(g.owns_item(loot->value));
    CHECK(kCatalog[loot->value].rarity != Rarity::Common);
    CHECK(g.item_in_use(loot->value)); // its place was empty
  }
  // Undoing a habit after the K.O. heals nobody and takes no loot back.
  g.undo_drink(at(0, 21));
  CHECK_EQ(g.state.boss.hp, 0);
}

// ------------------------------------------------------------------ the cat's room

TEST(shop_buy_place_and_undo) {
  Game g = fresh(at(0, 8));
  const int rug = 0, plant = 1, star_rug = 5, golden_fish = 9;
  CHECK(g.item_unlocked(rug));
  CHECK(!g.item_unlocked(plant)); // level 2
  CHECK_EQ(g.next_unlock(), plant);
  CHECK(!g.buy_item(rug, at(0, 9))); // no coins yet

  g.state.wallet.coins = 1000;
  CHECK(g.buy_item(rug, at(0, 9)));
  CHECK_EQ(g.state.wallet.coins, 1000 - balance::kCatalogRules[rug].price.coins);
  CHECK(g.owns_item(rug));
  CHECK_EQ(g.placed_item(RoomSpot::Rug), rug); // an empty spot is filled straight away
  CHECK(!g.buy_item(rug, at(0, 9)));           // only one of each

  g.undo_buy(rug, at(0, 9));
  CHECK_EQ(g.state.wallet.coins, 1000);
  CHECK(!g.owns_item(rug));
  CHECK_EQ(g.placed_item(RoomSpot::Rug), -1);

  CHECK(!g.buy_item(plant, at(0, 9))); // still locked
  g.state.wallet.xp_total = xp_to_reach(6);
  CHECK(g.buy_item(rug, at(0, 9)));
  CHECK(g.buy_item(star_rug, at(0, 9)));
  CHECK_EQ(g.placed_item(RoomSpot::Rug), rug); // a full spot keeps what it has
  g.place_item(star_rug);
  CHECK_EQ(g.placed_item(RoomSpot::Rug), star_rug);
  g.place_item(star_rug); // again: take it out
  CHECK_EQ(g.placed_item(RoomSpot::Rug), -1);
  g.place_item(plant); // not owned
  CHECK_EQ(g.placed_item(RoomSpot::Floor), -1);

  g.state.wallet.xp_total = xp_to_reach(99);
  CHECK(!g.item_unlocked(golden_fish)); // legendary items are never sold
  CHECK(!g.buy_item(golden_fish, at(0, 9)));
  CHECK(!g.buy_item(-1, at(0, 9)));
  CHECK(!g.buy_item(kCatalogCount, at(0, 9)));
  int next = g.next_unlock(); // what is left waits for something other than a level
  CHECK(next >= 0);
  if (next >= 0) CHECK(g.item_missing(next).gate != Gate::Level);
}

TEST(the_featured_stock_can_be_bought_before_its_gate) {
  Game g = fresh(at(0, 8));
  g.tick(at(0, 8)); // the first tick picks it
  int week = week_of_day(g.state.last_day);
  CHECK_EQ(g.state.featured.week, week);
  // The entries still locked that it may pick from: the kFeaturedFrom nearest by level.
  std::vector<int> locked;
  for (int item = 0; item < kCatalogCount; item++)
    if (g.item_price(item).sold() && !is_consumable(kCatalog[item].kind) && !g.item_unlocked(item) &&
        upgrade_base(item) < 0 && g.season_of_item(item) < 0)
      locked.push_back(item);
  std::stable_sort(locked.begin(), locked.end(), [&](int a, int b) { return g.item_level(a) < g.item_level(b); });
  int nearest = g.item_level(locked[balance::kFeaturedFrom - 1]);
  std::vector<int> picks(std::begin(g.state.featured.items), std::end(g.state.featured.items));
  for (int item : picks) {
    CHECK(item >= 0);
    CHECK(g.item_featured(item));
    CHECK(!g.item_unlocked(item));
    CHECK(g.item_level(item) <= nearest);
  }
  CHECK(picks[0] != picks[1] && picks[1] != picks[2] && picks[0] != picks[2]);
  int other = -1; // a locked entry that isn't featured stays locked
  for (int item : locked)
    if (!g.item_featured(item)) other = item;
  CHECK(other >= 0);

  g.state.wallet.coins = 100000, g.state.wallet.stars = 1000;
  CHECK(!g.buy_item(other, at(0, 9)));
  int first = picks[0];
  CHECK(g.buy_item(first, at(0, 9)));
  CHECK(g.owns_item(first));
  CHECK(!g.item_featured(first)); // bought: there is nothing left to feature
  g.undo_buy(first, at(0, 9));
  CHECK(!g.owns_item(first));
  CHECK(g.item_featured(first));

  // The same picks all week, even once more is unlocked, and after a save and a load.
  g.state.wallet.xp_total = xp_to_reach(8);
  g.tick(at(2, 9));
  CHECK(std::equal(picks.begin(), picks.end(), g.state.featured.items));
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK_EQ(h.state.featured.week, week);
  CHECK(std::equal(picks.begin(), picks.end(), h.state.featured.items));
  // A new week picks again.
  g.tick(at(7, 9));
  CHECK_EQ(g.state.featured.week, week_of_day(day_of(at(7, 9))));
}

TEST(level_up_unlocks_shop_items) {
  Game g = fresh(at(0, 8));
  g.state.wallet.xp_total = xp_to_reach(g.level() + 1) - 1;
  g.take_events();
  g.drink(at(0, 9));
  const std::vector<Event> events = g.take_events();
  const Event* unlocked = find_event(events, EventType::ItemUnlocked);
  CHECK(unlocked != nullptr);
  if (unlocked) CHECK_EQ(unlocked->value, 1); // the potted plant comes at level 2
  CHECK(g.item_unlocked(1));
}

TEST(mystery_gifts) {
  Game g = fresh(at(0, 8));
  g.add_task("Stretch", day_of(at(0, 8)), -1);
  g.complete_task(1, at(0, 8));
  perfect_day(g, 0);                            // a Perfect Day always brings a present ...
  for (int i = 0; i < 6; i++) g.pet(at(0, 21)); // more quests may be done, but one gift a day is the limit
  CHECK_EQ(g.state.room.gifts_waiting, 0);      // ... in the morning, when nothing can undo the day any more
  g.tick(at(1, 7));
  CHECK_EQ(g.day(day_of(at(0, 9))).gifts_found, 1);
  CHECK_EQ(g.state.room.gifts_waiting, 1);

  g.take_events();
  g.open_gift(at(0, 21));
  CHECK_EQ(g.state.room.gifts_waiting, 0);
  const std::vector<Event> first = g.take_events();
  const Event* opened = find_event(first, EventType::GiftOpened);
  CHECK(opened != nullptr);
  if (opened) CHECK(g.owns_item(opened->value));
  g.open_gift(at(0, 21)); // nothing left to open
  CHECK_EQ(g.state.room.gifts_opened, 1);

  // Once every item is owned, a present found earlier holds a toy, not coins, and no more are found.
  for (int i = 0; i < kCatalogCount; i++) g.state.room.owned[i] = (uint8_t)kCatalog[i].stack;
  g.state.room.gifts_waiting = 1;
  int coins = g.state.wallet.coins;
  g.open_gift(at(0, 21));
  CHECK_EQ(g.state.wallet.coins, coins);
  const std::vector<Event> second = g.take_events();
  opened = find_event(second, EventType::GiftOpened);
  CHECK(opened != nullptr);
  if (opened) CHECK_EQ(opened->value, -1);
}

TEST(room_saves_and_loads) {
  Game g = fresh(at(0, 8));
  g.state.wallet.coins = 500;
  g.buy_item(0, at(0, 9));
  g.state.room.gifts_waiting = 2;
  std::string text = g.serialize();
  CHECK(text.find("own rug_round 1\n") != std::string::npos); // saved by key ...
  CHECK(text.find("place 3 rug_round\n") != std::string::npos);
  CHECK(text.find("room 1 -1 -1 -1 0\n") != std::string::npos); // ... and by number, for older firmware
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK(h.owns_item(0));
  CHECK_EQ(h.placed_item(RoomSpot::Rug), 0);
  CHECK_EQ(h.state.room.gifts_waiting, 2);

  // A save from before the keys has only the "room" line. A spot holding an item that is not owned, doesn't exist
  // or belongs elsewhere is emptied on loading.
  std::string old; // the save without its "own" and "place" lines
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);)
    if (line.rfind("own ", 0) != 0 && line.rfind("place ", 0) != 0) old += line + "\n";
  CHECK(h.deserialize(old));
  CHECK(h.owns_item(0));
  CHECK_EQ(h.placed_item(RoomSpot::Rug), 0);
  std::string broken = old;
  broken.replace(broken.find("room 1 -1 -1 -1 0"), 17, "room 1 0 77 -1 -1");
  CHECK(h.deserialize(broken));
  for (int spot = 0; spot < kRoomSpots; spot++) CHECK_EQ(h.state.room.placed[spot], -1);
}

TEST(the_catalogue_is_saved_by_key) {
  Game g = fresh(at(0, 8));
  int night = find_catalog_entry("wall_night"), cushion = find_catalog_entry("cushion");
  CHECK(night >= 0 && cushion >= 0);
  Room& room = g.state.room;
  room.owned[night] = room.owned[cushion] = 1;
  room.wallpaper = night;
  room.placed[(int)RoomSpot::Floor] = cushion;
  std::string text = g.serialize();
  CHECK(text.find("wallpaper wall_night\n") != std::string::npos);
  // The "room" line only has room for the first 32 entries: these are past them, or not, and load by key either way.
  text += "own something_from_a_newer_firmware 3\nplace 1 something_else\n";
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.owns_item(night));
  CHECK(h.owns_item(cushion));
  CHECK_EQ(h.wallpaper(), night);
  CHECK_EQ(h.placed_item(RoomSpot::Floor), cushion);
  CHECK_EQ(h.placed_item(RoomSpot::WallRight), -1); // an unknown key leaves the spot empty

  // A wallpaper that isn't owned, or isn't a wallpaper, is taken down.
  std::string broken = g.serialize();
  broken.replace(broken.find("wallpaper wall_night"), 20, "wallpaper cushion");
  CHECK(h.deserialize(broken));
  CHECK_EQ(h.wallpaper(), -1);
}

TEST(the_catalogue_is_whole) {
  CHECK(kCatalogCount <= kCatalogSlots);
  // The first version's room items keep their numbers: older firmware reads them so.
  const char* const kFirst[] = {"rug_round",    "plant",       "fish_picture", "clock",
                                "scratch_post", "rug_star",    "moon_poster",  "fish_bowl",
                                "bunting",      "golden_fish", "rug_royal",    "rainbow_lamp"};
  for (int i = 0; i < 12; i++) CHECK(std::string(kCatalog[i].key) == kFirst[i]);
  for (int i = 0; i < kCatalogCount; i++) {
    CHECK_EQ(find_catalog_entry(kCatalog[i].key), i); // every key is used once
    const balance::CatalogRule& rule = balance::kCatalogRules[i];
    if (kCatalog[i].rarity == Rarity::Legendary || kCatalog[i].kind == Kind::Founder) CHECK(!rule.price.sold());
    if (rule.price.sold()) CHECK(rule.need.level >= 1);
  }
  // Every level up to kLevelsThatUnlock puts something new in the shop.
  for (int level = 2; level <= balance::kLevelsThatUnlock; level++) {
    bool something = false;
    for (int i = 0; i < kCatalogCount; i++)
      something |= balance::kCatalogRules[i].price.sold() && balance::kCatalogRules[i].need.level == level;
    if (!something) std::printf("  level %d unlocks nothing\n", level);
    CHECK(something);
  }
}

TEST(gates_say_what_is_missing) {
  Game g = fresh(at(0, 8));
  Requirement need{.level = 3, .bond_level = 2, .best_streak = 10, .bosses = 2, .stage = LifeStage::Adult};
  CHECK(g.check(need).gate == Gate::Level);
  CHECK_EQ(g.check(need).need, 3);
  g.state.wallet.xp_total = xp_to_reach(3);
  CHECK(g.check(need).gate == Gate::Bond);
  g.state.bond = balance::kBondPerLevel;
  CHECK(g.check(need).gate == Gate::Streak);
  g.state.streaks.best_overall = 10;
  CHECK(g.check(need).gate == Gate::Bosses);
  g.state.boss.defeated = 2;
  CHECK(g.check(need).gate == Gate::Stage);
  CHECK_EQ(g.check(need).need, (int)LifeStage::Adult);
  g.tick(at(balance::kYoungDays, 8)); // grown up
  CHECK(g.check(need).met());

  // The shop's gates use the same check: the aquarium needs bond 5 as well as its level.
  int aquarium = find_catalog_entry("aquarium");
  g.state.wallet.xp_total = xp_to_reach(balance::kCatalogRules[aquarium].need.level);
  g.state.bond = 0;
  CHECK(g.item_missing(aquarium).gate == Gate::Bond);
  CHECK(!g.item_unlocked(aquarium));
}

TEST(stars_buy_things_and_an_undo_gives_them_back) {
  Game g = fresh(at(0, 8));
  int night = find_catalog_entry("wall_night");
  const balance::CatalogRule& rule = balance::kCatalogRules[night];
  CHECK(rule.price.stars > 0);
  g.state.wallet.xp_total = xp_to_reach(rule.need.level);
  g.state.streaks.best_overall = rule.need.best_streak;
  CHECK(g.item_unlocked(night));
  g.state.wallet.stars = rule.price.stars - 1;
  CHECK(!g.buy_item(night, at(0, 9))); // one star short
  g.state.wallet.stars = rule.price.stars;
  CHECK(g.buy_item(night, at(0, 9)));
  CHECK_EQ(g.state.wallet.stars, 0);
  CHECK_EQ(g.wallpaper(), night); // the wall was bare: it goes straight up
  g.place_item(night);
  CHECK_EQ(g.wallpaper(), -1); // taken down again
  g.place_item(night);
  g.undo_buy(night, at(0, 9));
  CHECK_EQ(g.state.wallet.stars, rule.price.stars);
  CHECK(!g.owns_item(night));
  CHECK_EQ(g.wallpaper(), -1);
}

TEST(a_founders_cat_has_the_founder_items) {
  Game g;
  g.state.founder = true;
  g.begin(at(0, 8));
  int plaque = find_catalog_entry("founder_plaque");
  CHECK(g.owns_item(plaque));
  CHECK(g.item_in_use(plaque));
  CHECK(!g.item_price(plaque).sold());
  Game h = fresh(at(0, 8));
  CHECK(!h.owns_item(plaque));
  // Gifts never hold founder items: with everything else owned, a present is a toy.
  for (int i = 0; i < kCatalogCount; i++)
    if (i != plaque) h.state.room.owned[i] = (uint8_t)kCatalog[i].stack;
  h.state.room.gifts_waiting = 1;
  h.take_events();
  h.open_gift(at(0, 9));
  CHECK(!h.owns_item(plaque));
  const std::vector<Event> events = h.take_events();
  const Event* opened = find_event(events, EventType::GiftOpened);
  CHECK(opened != nullptr);
  if (opened) CHECK_EQ(opened->value, -1);
}

// Owning something, as a gift would give it (but not put on).
static void own(Game& g, int item) {
  g.state.room.owned[item] = 1;
}

TEST(the_cat_wears_one_thing_per_slot_and_one_coat) {
  Game g = fresh(at(0, 8));
  int collar = find_catalog_entry("wear_collar"), bell = find_catalog_entry("wear_bell");
  int bow = find_catalog_entry("wear_bow");
  int ginger = find_catalog_entry("fur_ginger"), grey = find_catalog_entry("fur_grey");
  CHECK(kCatalog[collar].kind == Kind::Wearable && kCatalog[collar].wear == WearSlot::Neck);
  CHECK(kCatalog[ginger].kind == Kind::Fur);
  CHECK_EQ(g.worn(WearSlot::Neck), -1);
  CHECK_EQ(g.fur(), -1);
  own(g, collar);
  own(g, bell);
  g.place_item(collar);
  CHECK_EQ(g.worn(WearSlot::Neck), collar);
  g.place_item(bell);
  CHECK_EQ(g.worn(WearSlot::Neck), bell); // swapped
  CHECK(!g.item_in_use(collar));
  own(g, bow);
  g.place_item(bow);
  CHECK_EQ(g.worn(WearSlot::Head), bow); // another slot: both are worn
  CHECK_EQ(g.worn(WearSlot::Neck), bell);
  g.place_item(bell);
  CHECK_EQ(g.worn(WearSlot::Neck), -1); // taken off
  own(g, ginger);
  own(g, grey);
  g.place_item(ginger);
  CHECK_EQ(g.fur(), ginger);
  g.place_item(grey);
  CHECK_EQ(g.fur(), grey);
  g.place_item(grey);
  CHECK_EQ(g.fur(), -1); // back to its own coat

  // What it wears is saved.
  g.place_item(bell);
  g.place_item(ginger);
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK(h.serialize() == g.serialize());
  CHECK_EQ(h.worn(WearSlot::Neck), bell);
  CHECK_EQ(h.worn(WearSlot::Head), bow);
  CHECK_EQ(h.worn(WearSlot::Face), -1);
  CHECK_EQ(h.fur(), ginger);
  // A save that says it wears something it doesn't own, or in the wrong slot, wears nothing there.
  std::string text = g.serialize();
  text.replace(text.find("wear 1 wear_bell"), 16, "wear 2 wear_bell");
  text.replace(text.find("own fur_ginger 1"), 16, "own fur_cream 1 ");
  Game k;
  CHECK(k.deserialize(text));
  CHECK_EQ(k.worn(WearSlot::Face), -1);
  CHECK_EQ(k.fur(), -1);
}

TEST(buying_a_wearable_puts_it_on_and_an_undo_takes_it_off) {
  Game g = fresh(at(0, 8));
  int collar = find_catalog_entry("wear_collar");
  const balance::CatalogRule& rule = balance::kCatalogRules[collar];
  g.state.wallet.xp_total = xp_to_reach(rule.need.level);
  g.state.bond = (rule.need.bond_level - 1) * balance::kBondPerLevel;
  g.state.wallet.coins = rule.price.coins;
  CHECK(g.item_missing(collar).gate == Gate::Stage); // a kitten can't wear it yet
  g.state.adopted_at -= (Time)balance::kKittenDays * 24 * 3600;
  CHECK(g.item_unlocked(collar));
  CHECK(g.buy_item(collar, at(0, 9)));
  CHECK_EQ(g.worn(WearSlot::Neck), collar);
  g.undo_buy(collar, at(0, 9));
  CHECK(!g.owns_item(collar));
  CHECK_EQ(g.worn(WearSlot::Neck), -1);
  CHECK_EQ(g.state.wallet.coins, rule.price.coins);
}

TEST(the_elder_portrait_is_for_an_elder_cat_and_goes_on_the_wall) {
  Game g = fresh(at(0, 8));
  int portrait = find_catalog_entry("elder_portrait");
  CHECK(portrait >= 0);
  CHECK(kCatalog[portrait].kind == Kind::RoomItem);
  const balance::CatalogRule& rule = balance::kCatalogRules[portrait];
  CHECK(rule.need.stage == LifeStage::Elder);
  g.state.wallet.xp_total = xp_to_reach(rule.need.level);
  g.state.wallet.coins = rule.price.coins, g.state.wallet.stars = rule.price.stars;
  g.state.adopted_at -= (Time)(balance::kAdultDays - 1) * 24 * 3600; // an adult, a day short
  CHECK(g.item_missing(portrait).gate == Gate::Stage);
  CHECK(!g.buy_item(portrait, at(0, 9)));
  g.state.adopted_at -= (Time)24 * 3600;
  CHECK(g.item_unlocked(portrait));
  CHECK(g.buy_item(portrait, at(0, 9)));
  CHECK_EQ(g.placed_item(RoomSpot::WallLeft), portrait);
  CHECK_EQ(g.state.wallet.coins, 0);
  CHECK_EQ(g.state.wallet.stars, 0);
  g.undo_buy(portrait, at(0, 9));
  CHECK(!g.owns_item(portrait));
  CHECK_EQ(g.placed_item(RoomSpot::WallLeft), -1);
}

TEST(fur_colours_are_bought_with_stars_and_never_in_gifts) {
  for (int i = 0; i < kCatalogCount; i++) {
    if (kCatalog[i].kind != Kind::Fur) continue;
    CHECK(balance::kCatalogRules[i].price.stars > 0);
    CHECK_EQ(balance::kCatalogRules[i].price.coins, 0);
  }
  // With everything but the coats owned, a present is a toy.
  Game g = fresh(at(0, 8));
  for (int i = 0; i < kCatalogCount; i++)
    if (kCatalog[i].kind != Kind::Fur) g.state.room.owned[i] = (uint8_t)kCatalog[i].stack;
  g.state.room.gifts_waiting = 1;
  g.take_events();
  g.open_gift(at(0, 9));
  const std::vector<Event> events = g.take_events();
  const Event* opened = find_event(events, EventType::GiftOpened);
  CHECK(opened != nullptr);
  if (opened) CHECK_EQ(opened->value, -1);
  CHECK_EQ(g.fur(), -1);
}

TEST(a_founders_cat_wears_the_founders_scarf) {
  Game g;
  g.state.founder = true;
  g.begin(at(0, 8));
  int scarf = find_catalog_entry("founder_scarf");
  CHECK(g.owns_item(scarf));
  CHECK_EQ(g.worn(WearSlot::Neck), scarf);
  CHECK(founders_only(scarf));
  Game h = fresh(at(0, 8));
  CHECK(!h.owns_item(scarf));
}

TEST(a_close_cat_brings_a_present_on_sunday_night) {
  // Day 0 is a Friday: day 2 is a Sunday. Two cats live the same weekend; only the closer one brings a present.
  Game close = fresh(at(0, 8)), distant = fresh(at(0, 8));
  close.state.bond = (balance::kBondPresentLevel - 1) * balance::kBondPerLevel;
  distant.state.bond = (balance::kBondPresentLevel - 2) * balance::kBondPerLevel;
  close.tick(at(2, 8));
  distant.tick(at(2, 8));
  int close_before = close.state.room.gifts_waiting, distant_before = distant.state.room.gifts_waiting;
  CHECK_EQ(close_before, distant_before); // Friday and Saturday brought none
  close.tick(at(3, 8));
  distant.tick(at(3, 8));
  CHECK_EQ(close.state.room.gifts_waiting - close_before, distant.state.room.gifts_waiting - distant_before + 1);
}

TEST(an_upgrade_needs_its_base_and_takes_its_place) {
  Game g = fresh(at(0, 8));
  int plant = find_catalog_entry("plant"), leafy = find_catalog_entry("plant_leafy");
  int flowering = find_catalog_entry("plant_flowering");
  CHECK_EQ(upgrade_base(leafy), plant);
  CHECK_EQ(upgrade_base(flowering), leafy);
  CHECK_EQ(upgrade_base(plant), -1);
  const balance::CatalogRule& rule = balance::kCatalogRules[leafy];
  CHECK(rule.price.coins >= 2 * balance::kCatalogRules[plant].price.coins); // about twice its base
  g.state.wallet.xp_total = xp_to_reach(rule.need.level);
  g.state.wallet.coins = rule.price.coins;
  CHECK(g.item_missing(leafy).gate == Gate::Base);
  CHECK_EQ(g.item_missing(leafy).need, plant);
  CHECK(!g.buy_item(leafy, at(0, 9)));
  own(g, plant);
  g.place_item(plant);
  CHECK(g.item_unlocked(leafy));
  CHECK(g.buy_item(leafy, at(0, 9)));
  CHECK_EQ(g.placed_item(RoomSpot::Floor), leafy); // it took the plant's place
  CHECK(g.owns_item(plant));                       // the plant is still owned
  g.undo_buy(leafy, at(0, 9));
  CHECK_EQ(g.placed_item(RoomSpot::Floor), plant); // the plant is back
  CHECK_EQ(g.state.wallet.coins, rule.price.coins);
  // Gifts never jump the base: while the plant isn't owned, no gift holds the leafy plant.
  Game h = fresh(at(0, 8));
  h.state.wallet.xp_total = xp_to_reach(rule.need.level);
  for (int i = 0; i < 40; i++) {
    bool had_plant = h.owns_item(plant);
    h.state.room.gifts_waiting = 1;
    h.open_gift(at(0, 9));
    if (!had_plant) CHECK(!h.owns_item(leafy));
  }
}

TEST(a_scene_is_a_whole_room_for_home) {
  Game g = fresh(at(0, 8));
  int garden = find_catalog_entry("scene_garden"), attic = find_catalog_entry("scene_attic");
  int stripes = find_catalog_entry("wall_stripes");
  const balance::CatalogRule& rule = balance::kCatalogRules[garden];
  CHECK_EQ(rule.price.coins, 0);
  CHECK(rule.price.stars >= 40);
  g.state.wallet.xp_total = xp_to_reach(rule.need.level);
  g.state.wallet.stars = rule.price.stars;
  own(g, stripes);
  g.place_item(stripes);
  CHECK(g.buy_item(garden, at(0, 9)));
  CHECK_EQ(g.scene(), garden);
  CHECK_EQ(g.wallpaper(), stripes); // kept for the first room
  own(g, attic);
  g.place_item(attic);
  CHECK_EQ(g.scene(), attic); // one at a time
  g.place_item(attic);
  CHECK_EQ(g.scene(), -1); // back to the first room
  g.place_item(garden);
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK(h.serialize() == g.serialize());
  CHECK_EQ(h.scene(), garden);
  // Gifts never hold scenes: with everything else owned, a present is a toy.
  Game k = fresh(at(0, 8));
  k.state.wallet.xp_total = xp_to_reach(rule.need.level);
  for (int i = 0; i < kCatalogCount; i++)
    if (kCatalog[i].kind != Kind::Scene) k.state.room.owned[i] = (uint8_t)kCatalog[i].stack;
  k.state.room.gifts_waiting = 1;
  k.take_events();
  k.open_gift(at(0, 9));
  const std::vector<Event> events = k.take_events();
  const Event* opened = find_event(events, EventType::GiftOpened);
  CHECK(opened != nullptr);
  if (opened) CHECK_EQ(opened->value, -1);
}

TEST(a_route_is_another_expedition_with_its_own_souvenirs) {
  Game g = fresh(at(0, 8));
  const int weights = 1;
  int tower = find_catalog_entry("route_tower");
  CHECK_EQ(route_type(tower), weights);
  const balance::CatalogRule& rule = balance::kCatalogRules[tower];
  g.state.wallet.xp_total = xp_to_reach(rule.need.level);
  g.state.wallet.coins = rule.price.coins;
  g.state.wallet.stars = rule.price.stars;
  CHECK(g.item_missing(tower).gate == Gate::Treasures);
  g.state.focus.completed = rule.need.treasures;
  CHECK_EQ(g.souvenirs_possible(weights), balance::kSouvenirsPerTheme);
  CHECK(g.buy_item(tower, at(0, 9)));
  CHECK_EQ(g.route_chosen(weights), tower); // bought: chosen straight away
  CHECK_EQ(g.souvenirs_possible(weights), 2 * balance::kSouvenirsPerTheme);

  // A weights trip now goes up the tower: its checkpoints, its treasure and its first souvenir (bit 6).
  g.activity_start(weights, at(0, 10));
  CHECK(std::string(g.trip_theme().journey) == "Titan's tower");
  g.take_events();
  g.tick(at(0, 10, 10));
  const std::vector<Event> events = g.take_events();
  const Event* checkpoint = last_event(events, EventType::Checkpoint);
  CHECK(checkpoint != nullptr);
  if (checkpoint) CHECK(checkpoint->text == "Stone guard beaten");
  g.tick(at(0, 10, 26));
  CHECK(g.state.focus.report.treasure);
  CHECK_EQ(g.state.focus.report.souvenir, balance::kSouvenirsPerTheme);
  CHECK_EQ(g.state.souvenirs[weights], 1u << balance::kSouvenirsPerTheme);
  CHECK(souvenir_name(weights, balance::kSouvenirsPerTheme) == "Iron ring");
  CHECK(souvenir_name(weights, 0) == "Sweatband");

  // Saved: the route chosen, and which expedition the trip was on.
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK(h.serialize() == g.serialize());
  CHECK_EQ(h.route_chosen(weights), tower);
  CHECK_EQ(h.state.focus.route, 1);

  // Not chosen any more: trips go back to the first expedition.
  g.activity_finish(at(0, 10, 27));
  g.place_item(tower);
  CHECK_EQ(g.route_chosen(weights), -1);
  g.activity_start(weights, at(0, 12));
  CHECK(std::string(g.trip_theme().journey) == "Iron dungeon");
}

TEST(traits_come_from_the_last_month) {
  Game g = fresh(at(0, 8));
  CHECK(g.main_trait() == Trait::None);
  int sweatband = find_catalog_entry("wear_sweatband");
  const balance::CatalogRule& rule = balance::kCatalogRules[sweatband];
  g.state.wallet.xp_total = xp_to_reach(rule.need.level);
  g.state.adopted_at -= (Time)balance::kKittenDays * 24 * 3600;
  CHECK(g.item_missing(sweatband).gate == Gate::Trait);
  // The activity goal met on enough of the last 30 days: an athletic cat.
  int today = g.state.last_day;
  for (int i = 0; i < balance::kTraitDaysNeeded - 1; i++)
    g.state.days[today - i].active_minutes = g.state.activity_goal;
  CHECK_EQ(g.trait_days(Trait::Athletic), balance::kTraitDaysNeeded - 1);
  CHECK(!g.has_trait(Trait::Athletic));
  g.state.days[today - balance::kTraitWindowDays].active_minutes = g.state.activity_goal; // outside the window
  CHECK(!g.has_trait(Trait::Athletic));
  g.state.days[today - balance::kTraitDaysNeeded + 1].active_minutes = g.state.activity_goal;
  CHECK(g.has_trait(Trait::Athletic));
  CHECK(g.main_trait() == Trait::Athletic);
  CHECK(g.item_unlocked(sweatband));
  // Splashier still: the water goal on more days makes it the main trait.
  for (int i = 0; i < balance::kTraitDaysNeeded + 2; i++)
    g.state.days[today - i].glass_minutes.assign((size_t)g.state.water_goal, 600);
  CHECK(g.main_trait() == Trait::Splashy);
  CHECK(g.has_trait(Trait::Athletic)); // it can have both
}

TEST(a_comeback_is_rested_and_welcomed) {
  Game g = fresh(at(0, 8));
  g.pet(at(0, 9)); // day 0: checked in
  CHECK_EQ(g.rested_days(day_of(at(1, 9))), 0);
  // Days 1 to 3 untouched: on day 4 the cat is rested for 3 days, and the easy quest says hello.
  int d = day_of(at(4, 9));
  CHECK_EQ(g.rested_days(d), 3);
  CHECK(g.welcome_back(d));
  CHECK_EQ(g.rested_xp_left(d), 3 * balance::kRestedXpPerDay);
  g.tick(at(4, 9));
  std::vector<Quest> quests = g.quests(at(4, 9));
  CHECK(quests[0].text == std::string("Welcome back! Pet the cat"));

  // A glass pays + kRestedXpPercent XP, and an undo takes exactly that back.
  int xp = g.state.wallet.xp_total;
  g.drink(at(4, 9, 1));
  int glass_xp = g.state.wallet.xp_total - xp;
  CHECK_EQ(glass_xp, balance::kRewardGlass.xp + balance::kRewardGlass.xp * balance::kRestedXpPercent / 100);
  g.undo_drink(at(4, 9, 2));
  CHECK_EQ(g.state.wallet.xp_total, xp);
  CHECK_EQ(g.rested_xp_left(d), 3 * balance::kRestedXpPerDay);

  // Once the rested XP is used up, habits pay as usual.
  g.state.water_goal = 99; // so every glass pays
  for (int i = 0; i < 40 && g.rested_xp_left(d) > 0; i++) g.drink(at(4, 10, i));
  CHECK_EQ(g.rested_xp_left(d), 0);
  int before = g.state.wallet.xp_total;
  g.drink(at(4, 11));
  CHECK_EQ(g.state.wallet.xp_total - before, balance::kRewardGlass.xp);

  // Petting the cat does the welcome-back quest. The next day it is not rested any more.
  g.pet(at(4, 12));
  CHECK(g.quests(at(4, 12))[0].done);
  CHECK_EQ(g.rested_days(d + 1), 0);
  CHECK(!g.welcome_back(d + 1));

  // One day off is rested, but not a welcome back.
  CHECK_EQ(g.rested_days(d + 2), 1);
  CHECK(!g.welcome_back(d + 2));
}

// ------------------------------------------------------------------ seasons

static int entry(const char* key) {
  return find_catalog_entry(key);
}

// Day 0 is Friday 11 December 2026: the Starlight season, which ends on 31 December (day 20).
TEST(the_season_track_pays_tiers_and_an_undo_takes_them_back) {
  Game g = fresh(at(0, 8));
  g.tick(at(0, 9));
  int d = day_of(at(0, 9));
  CHECK_EQ(season_of_day(d), 5);
  CHECK(std::string(season_name(5)) == "Starlight");
  CHECK_EQ(g.state.season.id, season_id(d));
  CHECK_EQ(g.season_tier(), 0);
  g.take_events();

  // Every 3rd tier pays a star; an undo that takes the XP back takes the star back too.
  g.state.water_goal = 99; // so every glass pays
  const int tier_xp = balance::kSeasonTierXp;
  g.state.season.xp = 3 * tier_xp - 1;
  int stars = g.state.wallet.stars;
  g.drink(at(0, 10));
  CHECK_EQ(g.season_tier(), 3);
  CHECK_EQ(g.state.wallet.stars, stars + balance::kSeasonTierStar.stars);
  std::vector<Event> events = g.take_events();
  const Event* tier = find_event(events, EventType::SeasonTier);
  CHECK(tier && tier->value == 3);
  g.undo_drink(at(0, 10, 1));
  CHECK_EQ(g.season_tier(), 2);
  CHECK_EQ(g.state.wallet.stars, stars);

  // Tier 10 gives the season's first item; an undo takes it away again.
  int lantern = entry("star_lantern");
  CHECK_EQ(season_item(5, 0), lantern);
  CHECK_EQ(g.season_of_item(lantern), 5);
  CHECK(!g.owns_item(lantern));
  g.state.season.xp = 10 * tier_xp - 1;
  g.drink(at(0, 11));
  CHECK_EQ(g.season_tier(), 10);
  CHECK(g.owns_item(lantern));
  CHECK(g.state.season.items & (1u << 10));
  g.undo_drink(at(0, 11, 1));
  CHECK(!g.owns_item(lantern));
  CHECK_EQ(g.state.season.items, 0u);

  // An item already owned pays stars instead.
  g.state.room.owned[lantern] = 1;
  stars = g.state.wallet.stars;
  g.drink(at(0, 12));
  CHECK_EQ(g.state.wallet.stars, stars + balance::kSeasonItemOwned.stars);
  CHECK_EQ(g.state.season.items, 0u);
  CHECK_EQ(g.state.room.owned[lantern], 1);

  // The track is kept in the save.
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK_EQ(h.state.season.id, g.state.season.id);
  CHECK_EQ(h.state.season.xp, g.state.season.xp);
  CHECK_EQ(h.season_tier(), 10);

  // The track never goes past its last tier.
  g.state.season.xp = 99 * tier_xp;
  CHECK_EQ(g.season_tier(), balance::kSeasonTiers);
  CHECK_EQ(g.season_xp_in_tier(), 0);
}

TEST(a_new_season_brings_a_new_track_stock_and_boss) {
  Game g = fresh(at(0, 8));
  g.tick(at(0, 9));
  g.state.wallet.xp_total = 1000000; // past every level gate
  int snow_rug = entry("rug_snow"), star_rug = entry("rug_starlight");
  CHECK(g.item_missing(star_rug).met());
  CHECK(g.item_missing(snow_rug).gate == Gate::Season);
  CHECK_EQ(g.item_missing(snow_rug).need, 0);

  // The season's last week has its own boss: Monday 28 December (day 17), as 4 January is in Snowfall.
  CHECK(season_boss_name(week_of_day(10)) == nullptr);
  CHECK(std::string(boss_name(week_of_day(day_of(at(17, 9))))) == "Tinsel Troll");
  CHECK(season_boss_name(week_of_day(day_of(at(10, 9)))) == nullptr);

  // 1 January 2027: Snowfall starts with a new track. The rugs swap over.
  g.state.season.xp = 5 * balance::kSeasonTierXp;
  g.take_events();
  g.tick(at(21, 9));
  std::vector<Event> events = g.take_events();
  const Event* started = find_event(events, EventType::SeasonStarted);
  CHECK(started && started->value == 0 && started->text == "Snowfall");
  CHECK_EQ(g.state.season.id, season_id(day_of(at(21, 9))));
  CHECK_EQ(g.season_tier(), 0);
  CHECK(g.item_missing(snow_rug).met());
  CHECK(g.item_missing(star_rug).gate == Gate::Season);

  // A season's items are in gifts and boxes from two seasons later: Starlight's from March (Blossom is next).
  int lantern = entry("star_lantern"), globe = entry("snow_globe");
  CHECK(!g.season_item_free(lantern));
  CHECK(!g.season_item_free(globe));
  CHECK(g.season_item_free(entry("plant")));
  g.tick(at(21 + 59, 9)); // 1 March 2027
  CHECK_EQ(season_of_day(day_of(at(80, 9))), 1);
  CHECK(g.season_item_free(lantern));
  CHECK(!g.season_item_free(globe));
}

// ------------------------------------------------------------------ the pantry and the shop's extras

static std::vector<int> quest_kinds(const Game& g, Time t) {
  std::vector<int> kinds;
  for (const Quest& q : g.quests(t)) kinds.push_back(q.kind);
  return kinds;
}

TEST(the_cat_eats_from_the_pantry) {
  Game g = fresh(at(0, 8));
  CHECK_EQ(g.meals_left(), balance::kStartKibble);
  g.tick(at(3, 9)); // a kitten needs no food
  CHECK_EQ(g.meals_left(), balance::kStartKibble);
  g.tick(at(7, 6)); // grown up, but before mealtime
  CHECK_EQ(g.meals_left(), balance::kStartKibble);
  g.take_events();
  g.tick(at(7, 8));
  CHECK_EQ(g.meals_left(), balance::kStartKibble - 1);
  CHECK(g.fed_today(at(7, 8)));
  CHECK(has_event(g.take_events(), EventType::Ate));
  g.tick(at(7, 20)); // once a day
  CHECK_EQ(g.meals_left(), balance::kStartKibble - 1);

  // The last meals: a reminder, then an empty pantry and a hungry cat.
  g.state.room.owned[entry("food_kibble")] = 1;
  g.tick(at(8, 8));
  CHECK(has_event(g.take_events(), EventType::PantryLow));
  g.tick(at(9, 8));
  CHECK(g.hungry(at(9, 8)));
  CHECK(has_event(g.take_events(), EventType::Hungry));
  CHECK(g.mood(at(9, 8)) == Mood::Hungry);
  int mood_hungry = g.stats(at(9, 8)).mood;
  // Kibble bought: it eats at the next tick, and its mood comes back.
  g.state.wallet.coins = 100;
  CHECK(g.buy_item(entry("food_kibble"), at(9, 8)));
  g.tick(at(9, 8));
  CHECK(!g.hungry(at(9, 8)));
  CHECK_EQ(g.meals_left(), 0);
  CHECK(g.mood(at(9, 8)) != Mood::Hungry);
  CHECK(g.stats(at(9, 8)).mood > mood_hungry); // (an overdue weigh-in scales every stat down)
}

TEST(special_meals_and_treats) {
  Game g = fresh(at(0, 8));
  int fish = entry("food_fish"), feast = entry("food_feast"), catnip = entry("treat_catnip");
  Room& room = g.state.room;
  room.owned[fish] = 2;
  room.owned[feast] = 1;
  room.owned[catnip] = 1;
  CHECK(g.use_item(fish, at(8, 6))); // before the day's kibble: instead of it
  CHECK_EQ(g.day(day_of(at(8, 6))).mood_bonus, balance::kSpecialMealMood);
  CHECK(!g.use_item(feast, at(8, 7))); // one special meal a day
  CHECK(!g.why_not_use(feast, at(8, 7)).empty());
  g.tick(at(8, 8));
  CHECK_EQ(g.meals_left(), balance::kStartKibble); // the fish dinner was the day's meal
  g.undo_use(fish, at(8, 9));
  CHECK_EQ((int)room.owned[fish], 2);
  CHECK_EQ(g.day(day_of(at(8, 9))).mood_bonus, 0);
  g.tick(at(8, 10));
  CHECK_EQ(g.meals_left(), balance::kStartKibble - 1); // so it eats its kibble after all

  // A feast can't be undone (it boosts the boss damage of the day).
  CHECK(g.use_item(feast, at(9, 12)));
  g.undo_use(feast, at(9, 12));
  CHECK_EQ((int)room.owned[feast], 0);

  int bond = g.state.bond;
  CHECK(g.use_item(catnip, at(9, 13)));
  CHECK_EQ(g.state.bond, bond + balance::kCatnipBond);
  CHECK(!g.use_item(catnip, at(9, 13))); // none left
  g.undo_use(catnip, at(9, 13));
  CHECK_EQ(g.state.bond, bond);
  CHECK_EQ((int)room.owned[catnip], 1);
}

TEST(a_boost_lasts_the_day) {
  Game g = fresh(at(0, 8));
  int bait = entry("boost_bait"), tea = entry("boost_tea");
  g.state.room.owned[bait] = 1;
  g.state.room.owned[tea] = 1;
  CHECK(g.use_item(bait, at(0, 9)));
  CHECK(!g.use_item(tea, at(0, 9))); // one boost a day
  g.undo_use(bait, at(0, 9));        // and it can't be taken back
  CHECK(g.boost_today(at(0, 9)) == Effect::BossBait);
  g.take_events();
  int hp = g.state.boss.hp;
  g.drink(at(0, 10));
  const std::vector<Event> events = g.take_events();
  const Event* hit = find_event(events, EventType::BossHit);
  int boosted = balance::kRewardGlass.damage * (100 + balance::kBossBaitDamagePercent) / 100;
  CHECK(hit != nullptr);
  if (hit) CHECK_EQ(hit->value, boosted);
  g.undo_drink(at(0, 10));
  CHECK_EQ(g.state.boss.hp, hp);    // the undo heals exactly what the boosted glass did
  CHECK(g.use_item(tea, at(1, 9))); // a new day, a new boost
}

TEST(streak_freezes_for_sale) {
  Game g = fresh(at(0, 8));
  CHECK_EQ(g.freeze_price(at(0, 9)), 0); // from level 5
  g.state.wallet.xp_total = xp_to_reach(balance::kFreezeLevel);
  g.state.wallet.coins = 2000;
  CHECK_EQ(g.freeze_price(at(0, 9)), balance::kFreezePrices[0]);
  CHECK(g.buy_freeze(at(0, 9)));
  CHECK_EQ(g.freeze_price(at(0, 9)), balance::kFreezePrices[1]);
  CHECK(g.buy_freeze(at(0, 9)));
  CHECK_EQ(g.state.streaks.freezes, balance::kMaxFreezes);
  CHECK_EQ(g.freeze_price(at(0, 9)), 0); // as many as can be held
  CHECK(!g.buy_freeze(at(0, 9)));
  g.undo_buy_freeze(at(0, 9));
  CHECK_EQ(g.state.wallet.coins, 2000 - balance::kFreezePrices[0]);
  CHECK_EQ(g.state.streaks.freezes, 1);
  g.state.streaks.freezes = 0;                                    // used up
  CHECK_EQ(g.freeze_price(at(0, 9)), balance::kFreezePrices[1]);  // still this month's second
  CHECK_EQ(g.freeze_price(at(21, 9)), balance::kFreezePrices[0]); // 1 January: the price drops back
}

TEST(a_quest_can_be_swapped) {
  Game g = fresh(at(0, 8));
  g.state.wallet.coins = 500;
  CHECK_EQ(g.reroll_price(at(0, 9)), 0); // from level 5
  g.state.wallet.xp_total = xp_to_reach(balance::kRerollLevel);
  int d = day_of(at(0, 9));
  std::vector<int> before = quest_kinds(g, at(0, 9));
  CHECK(g.reroll_quest(0, at(0, 9)));
  std::vector<int> after = quest_kinds(g, at(0, 9));
  CHECK(after[0] != before[0]);
  CHECK(after[1] == before[1] && after[2] == before[2]);
  CHECK_EQ(g.state.wallet.coins, 500 - balance::kRerollPrices[0]);
  CHECK_EQ(g.reroll_price(at(0, 9)), balance::kRerollPrices[1]);
  g.undo_reroll(0, at(0, 9));
  CHECK(quest_kinds(g, at(0, 9)) == before);
  CHECK_EQ(g.state.wallet.coins, 500);
  // A done quest stays.
  set_bit(g.state.days[d].quests_done, 1);
  CHECK(!g.reroll_quest(1, at(0, 9)));
  // Three a day.
  for (int i = 0; i < 3; i++) CHECK(g.reroll_quest(2, at(0, 9)));
  CHECK_EQ(g.reroll_price(at(0, 9)), 0);
  CHECK(!g.reroll_quest(0, at(0, 9)));
}

TEST(a_lost_streak_can_be_repaired_the_next_day) {
  Game g = fresh(at(0, 8));
  for (int d = 0; d < 5; d++) perfect_day(g, d);
  g.tick(at(5, 9));
  CHECK_EQ(g.state.streaks.overall, 5);
  g.tick(at(6, 9)); // day 5 missed: the streak is lost
  CHECK_EQ(g.state.streaks.overall, 0);
  int price = balance::kRepairStars + 5 / balance::kRepairStarsPerDays;
  CHECK_EQ(g.repair_price(at(6, 9)), price);
  g.state.wallet.stars = price - 1;
  CHECK(!g.repair_streak(at(6, 9)));
  g.state.wallet.stars = price;
  CHECK(g.repair_streak(at(6, 9)));
  CHECK_EQ(g.state.streaks.overall, 5);
  CHECK_EQ(g.state.wallet.stars, 0);
  CHECK_EQ(g.repair_price(at(6, 9)), 0); // once
  g.undo_repair(at(6, 9));
  CHECK_EQ(g.state.streaks.overall, 0);
  CHECK_EQ(g.state.wallet.stars, price);
  CHECK_EQ(g.repair_price(at(7, 9)), 0); // the day after it was lost only
}

TEST(a_mystery_box_holds_something_new) {
  Game g = fresh(at(0, 8));
  g.state.wallet.coins = 1000;
  g.state.wallet.stars = 20;
  CHECK(!g.box_for_sale()); // from level 10
  g.state.wallet.xp_total = xp_to_reach(balance::kBoxLevel);
  CHECK(g.box_for_sale());
  int item = g.buy_box(false, at(0, 9));
  CHECK(item >= 0);
  if (item >= 0) {
    CHECK(g.owns_item(item));
    CHECK(!is_consumable(kCatalog[item].kind));
    CHECK(g.item_unlocked(item) || !g.item_price(item).sold()); // nothing past its gate
  }
  CHECK_EQ(g.state.wallet.coins, 1000 - balance::kBoxPriceCoins.coins);
  CHECK(g.buy_box(true, at(0, 9)) >= 0);
  CHECK_EQ(g.state.wallet.stars, 20 - balance::kBoxPriceStars.stars);
}

TEST(away_mode_pauses_food_quests_and_streaks) {
  Game g = fresh(at(0, 8));
  g.state.room.owned[entry("food_kibble")] = 0;
  CHECK_EQ(g.away_days_left(at(8, 6)), balance::kAwayDaysPerYear);
  CHECK(g.start_away(3, at(8, 6)));
  CHECK(!g.start_away(2, at(8, 6))); // already away
  CHECK_EQ(g.away_days_left(at(8, 6)), balance::kAwayDaysPerYear - 3);
  g.tick(at(8, 9));
  g.state.streaks.overall = 4;
  CHECK(!g.hungry(at(8, 9)));           // no food needed
  CHECK(g.quests(at(8, 9)).empty());    // no quests
  g.tick(at(11, 9));                    // days 8, 9 and 10 missed while away
  CHECK_EQ(g.state.streaks.overall, 4); // the streak waited
  CHECK(g.hungry(at(11, 9)));           // back: the cat needs feeding again
  CHECK(!g.quests(at(11, 9)).empty());

  // Back early: the days not used come back.
  Game h = fresh(at(0, 8));
  CHECK(h.start_away(5, at(8, 9)));
  h.end_away(at(9, 9)); // days 8 and 9 used
  CHECK(!h.away(day_of(at(9, 9))));
  CHECK_EQ(h.away_days_left(at(9, 9)), balance::kAwayDaysPerYear - 2);
  CHECK(!h.start_away(balance::kAwayDaysPerYear, at(10, 9))); // more than is left
}

TEST(the_pantry_saves_and_loads) {
  Game g = fresh(at(0, 8));
  int fish = entry("food_fish"), tea = entry("boost_tea");
  g.state.room.owned[fish] = 2;
  g.state.room.owned[tea] = 1;
  g.use_item(fish, at(8, 6));
  g.use_item(tea, at(8, 6));
  g.state.wallet.xp_total = xp_to_reach(balance::kRerollLevel);
  g.state.wallet.coins = 100;
  g.reroll_quest(0, at(8, 7));
  g.start_away(2, at(12, 9));
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK(h.boost_today(at(8, 9)) == Effect::FocusTea);
  CHECK_EQ(h.day(day_of(at(8, 9))).mood_bonus, balance::kSpecialMealMood);
  CHECK(quest_kinds(h, at(8, 9)) == quest_kinds(g, at(8, 9)));
  CHECK(h.away(day_of(at(13, 9))));

  // A save from before the pantry: the cat gets its week of kibble.
  std::string old;
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);)
    if (line.rfind("pantry ", 0) != 0 && line.rfind("own food_", 0) != 0) old += line + "\n";
  Game k;
  CHECK(k.deserialize(old));
  CHECK_EQ(k.meals_left(), balance::kStartKibble);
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
  int coins = g.state.wallet.coins;
  g.undo_vitamin(0, at(0, 8, 42));
  CHECK_EQ(g.vitamins_taken(at(0, 9)), 1);
  CHECK(g.state.wallet.coins < coins);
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

TEST(turn_screen_setting_saves_and_old_saves_keep_it_on) {
  Game g = fresh();
  CHECK(g.state.settings.turn_screen); // on for a new game
  g.set_turn_screen(false);
  CHECK(g.needs_save);
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(!h.state.settings.turn_screen);

  // An older save: the settings line ends at the focus minutes. Turning is on, and the lines after it still load.
  std::string old_save;
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.rfind("settings", 0) == 0) line = line.substr(0, line.rfind(' '));
    old_save += line + "\n";
  }
  CHECK(old_save != text);
  Game old;
  CHECK(old.deserialize(old_save));
  CHECK(old.state.settings.turn_screen);
  CHECK_EQ(old.state.settings.focus_minutes, g.state.settings.focus_minutes);
  CHECK_EQ(old.state.settings.volume[kSoundAlarm], g.state.settings.volume[kSoundAlarm]);
}

// ------------------------------------------------------------------ reminders and quiet hours

// Run the once-a-second tick at a time and return what it announced.
static std::vector<Event> tick_at(Game& g, Time now) {
  g.take_events();
  g.tick(now);
  return g.take_events();
}

TEST(quiet_hours_hold_reminders) {
  Game g = fresh(at(0, 8));
  CHECK(g.quiet_hours(at(0, 8, 59)));
  CHECK(!g.quiet_hours(at(0, 9)));
  CHECK(!g.quiet_hours(at(0, 21, 59)));
  CHECK(g.quiet_hours(at(0, 22)));
  CHECK(g.quiet_hours(at(1, 1))); // past midnight, still the same game day
  g.set_weigh_in_minute(7 * 60);  // set inside quiet hours: waits until 09:00
  CHECK(!has_event(tick_at(g, at(0, 8, 30)), EventType::WeighInDue));
  CHECK(!has_event(tick_at(g, at(0, 8, 30)), EventType::WaterDue));
  std::vector<Event> nine = tick_at(g, at(0, 9));
  CHECK(has_event(nine, EventType::WeighInDue));
  CHECK(has_event(nine, EventType::VitaminDue));
  CHECK(has_event(nine, EventType::WaterDue));
  int d = day_of(at(0, 9));
  g.add_task("Late call", d, 23 * 60);
  CHECK(!has_event(tick_at(g, at(0, 23)), EventType::TaskDue));
  CHECK(!g.ignored(at(0, 23)).any());
}

TEST(water_reminder_every_hour_until_goal) {
  Game g = fresh(at(0, 8));
  std::vector<Event> nine = tick_at(g, at(0, 9));
  CHECK(has_event(nine, EventType::WaterDue));
  CHECK(!has_event(tick_at(g, at(0, 9, 10)), EventType::WaterDue)); // once an hour
  CHECK(!g.ignored(at(0, 9, 14)).water);
  CHECK(g.ignored(at(0, 9, 15)).water);
  CHECK(g.mood(at(0, 9, 15)) == Mood::Thirsty);
  g.drink(at(0, 9, 20));
  CHECK(!g.ignored(at(0, 9, 30)).water);
  CHECK(has_event(tick_at(g, at(0, 10)), EventType::WaterDue));
  CHECK(g.ignored(at(0, 10, 15)).water); // the 09:20 glass was last hour
  // Started late in the hour: no reminder (it would already count as ignored) until the next hour.
  Game late = fresh(at(0, 11, 30));
  CHECK(!has_event(tick_at(late, at(0, 11, 30)), EventType::WaterDue));
  CHECK(!late.ignored(at(0, 11, 45)).water);
  // No more reminders once the goal is met.
  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(0, 10, 30));
  CHECK(!has_event(tick_at(g, at(0, 11)), EventType::WaterDue));
  CHECK(!g.ignored(at(0, 11, 30)).water);
}

TEST(water_combo_pays_for_reminders_answered_in_a_row) {
  Game g = fresh(at(0, 8));
  g.set_water_goal(balance::kWaterGoalMax); // the reminders go on all day
  int d = day_of(at(0, 9));
  auto combo_paid = [&] { return g.day(d).earned.times[(int)Source::WaterCombo]; };
  int last = 9 + balance::kWaterComboLength - 1;
  for (int hour = 9; hour < last; hour++) {
    CHECK(has_event(tick_at(g, at(0, hour)), EventType::WaterDue));
    g.drink(at(0, hour, 5));
  }
  CHECK_EQ(g.water_combo(d), balance::kWaterComboLength - 1);
  CHECK_EQ(combo_paid(), 0);
  tick_at(g, at(0, last));
  int coins = g.state.wallet.coins, xp = g.state.wallet.xp_total;
  g.drink(at(0, last, balance::kWaterIgnoredMin - 1)); // just in time
  CHECK(has_event(g.take_events(), EventType::WaterCombo));
  CHECK_EQ(combo_paid(), 1);
  CHECK_EQ(g.state.wallet.xp_total - xp, balance::kRewardGlass.xp + balance::kRewardWaterCombo.xp);
  // Undoing the glass that made the run takes the reward back, and drinking again pays again.
  g.undo_drink(at(0, last, 20));
  CHECK_EQ(combo_paid(), 0);
  CHECK_EQ(g.state.wallet.coins, coins);
  CHECK_EQ(g.state.wallet.xp_total, xp);
  g.drink(at(0, last, 10));
  CHECK_EQ(combo_paid(), 1);
  // Once a day: a longer run pays nothing more.
  tick_at(g, at(0, last + 1));
  g.drink(at(0, last + 1, 5));
  CHECK_EQ(g.water_combo(d), balance::kWaterComboLength + 1);
  CHECK_EQ(combo_paid(), 1);

  // A reminder answered late ends the run; the next run starts from nothing.
  Game h = fresh(at(0, 8));
  h.set_water_goal(balance::kWaterGoalMax);
  for (int hour = 9; hour <= 9 + balance::kWaterComboLength; hour++) {
    tick_at(h, at(0, hour));
    h.drink(at(0, hour, hour == 10 ? balance::kWaterIgnoredMin : 5)); // 10:00 answered too late
  }
  CHECK_EQ(h.water_combo(d), balance::kWaterComboLength - 1);
  CHECK_EQ(h.day(d).earned.times[(int)Source::WaterCombo], 0);
  tick_at(h, at(0, 10 + balance::kWaterComboLength));
  h.drink(at(0, 10 + balance::kWaterComboLength, 1));
  CHECK_EQ(h.day(d).earned.times[(int)Source::WaterCombo], 1);
}

TEST(bonus_glasses_past_the_goal) {
  Game g = fresh();
  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(0, 10));
  int xp = g.xp_in_level(), coins = g.state.wallet.coins;
  CHECK(g.is_bonus_glass(g.state.water_goal + 1));
  g.drink(at(0, 11));
  CHECK_EQ(g.xp_in_level() - xp, balance::kRewardBonusGlass.xp);
  CHECK_EQ(g.state.wallet.coins - coins, balance::kRewardBonusGlass.coins);
  g.undo_drink(at(0, 11));
  CHECK_EQ(g.xp_in_level(), xp);
  CHECK_EQ(g.state.wallet.coins, coins);
  for (int i = 0; i < balance::kWaterRewardExtra; i++) g.drink(at(0, 12));
  xp = g.xp_in_level();
  g.drink(at(0, 13)); // past the bonus glasses: no reward
  CHECK(!g.is_bonus_glass(g.state.water_goal + balance::kWaterRewardExtra + 1));
  CHECK_EQ(g.xp_in_level(), xp);
}

TEST(daily_weigh_in_reminder_and_heavy_cat) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8));
  CHECK(!has_event(tick_at(g, at(0, 9)), EventType::WeighInDue)); // already weighed today
  g.set_weigh_in_minute(10 * 60);
  g.take_vitamin(0, at(1, 9, 30));
  CHECK(!has_event(tick_at(g, at(1, 9, 59)), EventType::WeighInDue));
  CHECK(has_event(tick_at(g, at(1, 10)), EventType::WeighInDue));
  CHECK(!g.ignored(at(1, 10, 59)).weigh_in);
  CHECK(g.ignored(at(1, 11)).weigh_in);
  CHECK(g.mood(at(1, 11)) == Mood::Heavy);
  g.log_weight(80, at(1, 11, 5));
  CHECK(!g.ignored(at(1, 11, 10)).weigh_in);
}

TEST(ignored_vitamin_makes_the_cat_unwell) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8));
  tick_at(g, at(0, 9));
  CHECK(!g.ignored(at(0, 9, 59)).vitamin);
  CHECK(g.ignored(at(0, 10)).vitamin);
  CHECK(g.mood(at(0, 10)) == Mood::Unwell);
  g.take_vitamin(0, at(0, 10, 5));
  CHECK(!g.ignored(at(0, 10, 10)).vitamin);
}

TEST(activity_reminder_and_restless_cat) {
  Game g = fresh(at(0, 8));
  g.log_weight(80, at(0, 8));
  g.take_vitamin(0, at(0, 9));
  g.set_activity_minute(14 * 60);
  std::vector<Event> due = tick_at(g, at(0, 14));
  CHECK(has_event(due, EventType::ActivityDue));
  CHECK(!g.ignored(at(0, 14, 59)).activity);
  CHECK(g.ignored(at(0, 15)).activity);
  CHECK(g.mood(at(0, 15)) == Mood::Restless);
  g.activity_start(0, at(0, 15, 5));
  CHECK(!g.ignored(at(0, 15, 10)).activity); // a running timer counts as doing it
  g.activity_finish(at(0, 15, 15));
  CHECK(g.ignored(at(0, 15, 20)).activity); // 10 of 30 minutes: still short of the goal
  g.activity_start(0, at(0, 15, 20));
  g.activity_finish(at(0, 15, 45));
  CHECK(!g.ignored(at(0, 15, 50)).activity);
  // A goal already met: no reminder.
  Game h = fresh(at(0, 8));
  move(h, 0, 10, 30);
  CHECK(!has_event(tick_at(h, at(0, 18)), EventType::ActivityDue));
}

TEST(tasks_overdue_after_their_time) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 9));
  int id = g.add_task("Call mum", d, 17 * 60);
  const Task& task = g.state.tasks[0];
  CHECK(has_event(tick_at(g, at(0, 17)), EventType::TaskDue));
  CHECK(!g.task_overdue(task, at(0, 17, 14)));
  CHECK(g.task_overdue(task, at(0, 17, 15)));
  CHECK(!g.task_overdue(task, at(0, 22, 30))); // quiet hours
  CHECK(g.task_overdue(task, at(1, 9, 30)));   // carried over to the next day
  g.complete_task(id, at(1, 9, 40));
  CHECK(!g.task_overdue(task, at(1, 9, 45)));
  g.add_task("Tomorrow", d + 2, 9 * 60);
  CHECK(!g.task_overdue(g.state.tasks[1], at(1, 12)));
}

TEST(reminder_settings_save_and_old_saves_load) {
  Game g = fresh(at(0, 8));
  g.set_weigh_in_minute(7 * 60 + 30);
  g.set_activity_minute(-15);
  CHECK_EQ(g.state.activity_minute, 24 * 60 - 15);
  g.set_volume(kSoundReminder, 40);
  tick_at(g, at(0, 9));
  g.state.days[day_of(at(0, 9))].activity_reminded = true;
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK_EQ(h.state.weigh_in_minute, 7 * 60 + 30);
  CHECK_EQ(h.state.settings.volume[kSoundReminder], 40);
  CHECK(h.day(day_of(at(0, 9))).activity_reminded);
  CHECK(bit_is_set(h.day(day_of(at(0, 9))).water_reminded, 9));

  // An older save: no reminders line, three volumes, day lines ending at activity_xp.
  std::string old_save;
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    if (line.rfind("reminders", 0) == 0) continue;
    if (line.rfind("volume", 0) == 0) line = "volume 80 50 100";
    if (line.rfind("day", 0) == 0) { // keep "day" and its first 17 values, up to activity_xp
      std::istringstream words(line);
      std::string word, kept;
      for (int i = 0; i < 18 && words >> word; i++) kept += (i ? " " : "") + word;
      line = kept;
    }
    old_save += line + "\n";
  }
  Game old;
  CHECK(old.deserialize(old_save));
  CHECK_EQ(old.state.weigh_in_minute, balance::kWeighInReminderMin);
  CHECK_EQ(old.state.activity_minute, balance::kDefaultActivityReminderMin);
  CHECK_EQ(old.state.settings.volume[kSoundReminder], 100);
  CHECK(!old.day(day_of(at(0, 9))).activity_reminded);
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

// The trend is a straight line through the last 3 weeks of weigh-ins; the needed pace runs
// from the 7-day average to the goal on the plan's goal date.
TEST(plan_trend_and_needed_pace) {
  Game g = fresh(at(0, 8));
  g.log_weight(100, at(0, 8));
  PlanInfo p = g.plan(at(0, 9));
  CHECK(!p.has_trend); // one weigh-in: no trend yet
  CHECK(p.has_required);
  CHECK(std::fabs(p.required_pace - 0.5f) < 0.001f); // the plan itself: 10 kg in 20 weeks

  g.log_weight(99, at(30, 8)); // an old weigh-in, outside the 3 weeks below: ignored
  for (int d = 31; d <= 44; d++) g.log_weight(99.f - 0.1f * (float)(d - 30), at(d, 8)); // 0.7 kg a week
  p = g.plan(at(44, 9));
  CHECK(p.has_trend);
  CHECK(std::fabs(p.trend_pace - 0.7f) < 0.01f);
  CHECK(std::fabs(p.trend_kg - 97.6f) < 0.01f);
  // Average 97.9 kg (mean day 41), goal 90 kg on day 140: 7.9 kg in 99 days.
  CHECK(std::fabs(p.required_pace - 7.9f / (99.f / 7.f)) < 0.01f);
  CHECK(!p.goal_reached);

  g.set_weight_goal(98, at(44, 10));
  p = g.plan(at(44, 11));
  CHECK(p.goal_reached);
  CHECK(!p.has_required);

  Game gaining = fresh(at(0, 8));
  gaining.log_weight(80, at(0, 8));
  CHECK(!gaining.plan(at(3, 9)).has_trend); // needs weigh-ins a week apart
  gaining.log_weight(81, at(7, 8));
  CHECK(std::fabs(gaining.plan(at(7, 9)).trend_pace + 1.f) < 0.01f); // gaining 1 kg a week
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
  CHECK_EQ(h.state.tasks.size(), 2u); // perfect_day's task, then this one
  CHECK(h.state.tasks[1].title == "Water the plants");
  CHECK(h.state.vitamins[0].name == "Multivitamin");
  CHECK_EQ(h.stats(at(0, 20)).hydration, g.stats(at(0, 20)).hydration);
  CHECK(h.state.activity.active);
  CHECK_EQ(h.activity_elapsed(at(0, 21)), 600);
  CHECK(h.state.plan.mode == PlanMode::TargetDate);
  CHECK(!h.state.settings.sound);
  CHECK(!h.deserialize("garbage"));
  CHECK(!h.deserialize("version 999\n"));
}

// Every save in tests/saves/ was written by earlier firmware and must still load, keep its history, and survive
// another save and load unchanged.
TEST(old_saves_still_load) {
  std::string current_version = fresh().serialize();
  current_version = current_version.substr(0, current_version.find('\n')); // "version N"
  bool has_current = false;
  int count = 0;
  for (const auto& entry : std::filesystem::directory_iterator(SAVES_DIR)) {
    if (entry.path().extension() != ".txt") continue;
    count++;
    std::ifstream file(entry.path());
    std::stringstream text;
    text << file.rdbuf();
    Game g;
    bool loaded = g.deserialize(text.str());
    if (!loaded) std::printf("  cannot load %s\n", entry.path().filename().c_str());
    CHECK(loaded);
    if (!loaded) continue;
    CHECK(g.state.alarm.enabled);
    if (entry.path().filename().string().rfind("v1_", 0) == 0) {
      // Before the fresh start: a new founder's game with the old settings, and none of the history.
      CHECK(g.started_over());
      CHECK(g.state.founder);
      CHECK(g.state.weights.empty() && g.state.tasks.empty() && g.state.days.empty());
      CHECK_EQ(g.level(), 1);
      CHECK_EQ(g.state.wallet.coins, 0);
      CHECK_EQ(g.state.vitamins.size(), 1u);
      CHECK(!g.state.activity.active);
    } else {
      CHECK(!g.started_over());
      CHECK_EQ(g.state.weights.size(), 9u);
      CHECK(g.state.tasks.size() >= 2u);
      CHECK(g.state.days.size() >= 9u);
      CHECK(g.level() > 1);
      CHECK(g.state.wallet.stars > 0);
      CHECK(g.state.activity.active);
    }
    if (g.started_over()) g.begin(make_time(2026, 12, 20, 9, 0)); // as the app does: the new cat's first day
    Game h;
    CHECK(h.deserialize(g.serialize()));
    CHECK(h.serialize() == g.serialize());
    if (text.str().rfind(current_version + "\n", 0) == 0) has_current = true;
  }
  CHECK(count >= 3);
  CHECK(has_current); // raising kSaveVersion needs a save of the new version in tests/saves/

  // The settings a version 1 save brings to the new game, including the optional ones early saves lack.
  std::ifstream full_file(std::string(SAVES_DIR) + "/v1_full.txt");
  std::stringstream full_text;
  full_text << full_file.rdbuf();
  CHECK(full_text.str().find("alarm 1 ") != std::string::npos); // the alarm was on, so it still is
  Game g;
  CHECK(g.deserialize(full_text.str()));
  CHECK(g.state.vitamins[0].name == "Multivitamin");
  CHECK(g.state.water_goal > 0 && g.state.activity_goal > 0);
  CHECK(g.state.plan.pace > 0);
  CHECK(g.state.plan.mode == PlanMode::Pace); // the plan starts again
  CHECK(g.needs_save);
  g.begin(at(0, 9)); // the app adopts the new cat
  CHECK_EQ(g.state.adopted_at, at(0, 9));
  CHECK(!g.started_over());
  std::ifstream file(std::string(SAVES_DIR) + "/v1_early.txt");
  std::stringstream text;
  text << file.rdbuf();
  Game early;
  CHECK(early.deserialize(text.str()));
  CHECK_EQ(early.state.weigh_in_minute, fresh().state.weigh_in_minute);
  CHECK_EQ(early.state.settings.volume[kSoundReminder], fresh().state.settings.volume[kSoundReminder]);
  CHECK(early.state.plan.pace > 0);
}

// A save from newer firmware, or with no version, is refused rather than read wrongly.
TEST(save_versions_outside_the_known_range_are_refused) {
  std::string text = fresh(at(0, 8)).serialize();
  int current = 0;
  CHECK(std::sscanf(text.c_str(), "version %d", &current) == 1);
  Game g;
  CHECK(g.deserialize(text));
  std::string body = text.substr(text.find('\n') + 1);
  CHECK(!g.deserialize("version 0\n" + body));
  CHECK(!g.deserialize("version " + std::to_string(current + 1) + "\n" + body));
  CHECK(!g.deserialize(body));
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

// ------------------------------------------------------------------ turning the screen (hal/screen_turn.hpp)

TEST(screen_turn_angle_from_gravity) {
  CHECK(std::fabs(hal::upright_angle(0, 1)) < 0.01f); // held the normal way up
  // Turned a quarter clockwise, gravity points to the panel's left: the picture turns a quarter back.
  CHECK(std::fabs(hal::upright_angle(-1, 0) - 90) < 0.01f);
  CHECK(std::fabs(hal::upright_angle(1, 0) + 90) < 0.01f);
  CHECK(std::fabs(std::fabs(hal::upright_angle(0, -1)) - 180) < 0.01f); // upside down
  CHECK(std::fabs(hal::turn_wrap(190) + 170) < 0.01f);
  CHECK(std::fabs(hal::turn_wrap(-540) - 180) < 0.01f || std::fabs(hal::turn_wrap(-540) + 180) < 0.01f);
}

TEST(screen_turn_upright_calibration) {
  // Held "straight" by its owner, the board read -10 degrees. After Set upright, that position reads 0 and the
  // rest move with it.
  float pi = 3.14159265f;
  float straight_x = std::sin(10 * pi / 180), straight_y = std::cos(10 * pi / 180);
  CHECK(std::fabs(hal::upright_angle(straight_x, straight_y) + 10) < 0.01f);
  float x = straight_x, y = straight_y;
  hal::turn_gravity(x, y, -10);
  CHECK(std::fabs(hal::upright_angle(x, y)) < 0.01f);
  CHECK(std::fabs(std::hypot(x, y) - 1) < 0.001f); // turned, not stretched
  x = -1, y = 0; // a quarter turn clockwise from the board's own upright: 90 before, 100 after
  hal::turn_gravity(x, y, -10);
  CHECK(std::fabs(hal::upright_angle(x, y) - 100) < 0.01f);
}

TEST(screen_turn_follower_glides_and_ignores_wobble) {
  hal::TurnFollower turn;
  turn.tilt(0.03f, 1); // under 2 degrees: a wobble
  CHECK(turn.target == 0);
  turn.tilt(0.1f, 0.2f); // nearly flat: no say over the angle
  CHECK(turn.target == 0);
  turn.tilt(-1, 0); // stood on its side
  CHECK(std::fabs(turn.target - 90) < 0.01f);
  CHECK(turn.advance(16));
  CHECK(turn.angle > 0 && turn.angle < 90); // on its way, not there yet
  for (int i = 0; i < 200; i++) turn.advance(16);
  CHECK(turn.angle == turn.target);
  CHECK(!turn.advance(16)); // arrived: nothing more to send

  // From 170 to -170 goes the short way, through 180.
  turn.angle = turn.target = 170;
  turn.tilt(std::sin(-170 * 3.14159265f / 180) * -1, std::cos(-170 * 3.14159265f / 180));
  CHECK(std::fabs(turn.target + 170) < 0.01f);
  turn.advance(16);
  CHECK(turn.angle > 170 || turn.angle < -170);
}

TEST(screen_turn_follows_the_sides_of_the_case) {
  float pi = 3.14159265f;
  auto tilt_to = [&](hal::TurnFollower& turn, float degrees) {
    // Gravity on the panel for a device turned so that upright_angle() reads `degrees`.
    turn.tilt(-std::sin(degrees * pi / 180), std::cos(degrees * pi / 180));
  };
  hal::TurnFollower turn;
  turn.step_deg = hal::kTurnCaseStepDeg; // half a side: 12.9 degrees
  CHECK(std::fabs(hal::kTurnCaseStepDeg * 28 - 360) < 0.01f);
  tilt_to(turn, 5); // within half a step: stays put
  CHECK(turn.target == 0);
  tilt_to(turn, 10); // past half a step and the dead zone: the next step, exactly
  CHECK(std::fabs(turn.target - hal::kTurnCaseStepDeg) < 0.01f);
  tilt_to(turn, 6); // back a little, between steps: no flicking back
  CHECK(std::fabs(turn.target - hal::kTurnCaseStepDeg) < 0.01f);
  tilt_to(turn, -100); // turned further: the nearest step, -8 (four sides)
  CHECK(std::fabs(turn.target + 8 * hal::kTurnCaseStepDeg) < 0.01f);
  tilt_to(turn, 179); // upside down is a step too
  CHECK(std::fabs(std::fabs(turn.target) - 180) < 0.01f);
}

TEST(screen_turn_picture_and_touch_agree) {
  // A picture where every pixel holds its own position, so it shows where each panel pixel came from.
  const int n = hal::kTurnScreen;
  std::vector<uint16_t> picture((size_t)n * n);
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) picture[(size_t)y * n + x] = (uint16_t)((y % 256) * 256 + x % 256);

  for (float angle : {0.0f, 33.0f, 90.0f, -127.5f, 180.0f}) {
    std::vector<uint16_t> band(n);
    for (int y : {100, 233, 400}) {
      hal::turn_band(picture.data(), angle, 0, y, n - 1, y, band.data());
      for (int x : {120, 233, 300}) {
        int px = x, py = y;
        hal::turn_touch(angle, px, py);
        // A touch on a panel pixel lands on the picture pixel that panel pixel shows (or right next to it).
        uint16_t shown = band[(size_t)x];
        CHECK(std::abs((shown & 255) - px % 256) <= 1);
        CHECK(std::abs((shown >> 8) - py % 256) <= 1);
      }
    }
  }
  // Not turned, the band is the picture itself.
  std::vector<uint16_t> band(n);
  hal::turn_band(picture.data(), 0, 0, 7, n - 1, 7, band.data());
  CHECK(std::equal(band.begin(), band.end(), picture.begin() + 7 * n));
}

TEST(screen_turn_upside_down_is_the_picture_backwards) {
  // Turned by half a circle (14 steps of the case, as TurnFollower gets there), each panel pixel shows the picture
  // pixel opposite it through the centre: exactly, with nothing lost to rounding. A band of several rows, part
  // way across, checks the rows are packed one after another.
  const int n = hal::kTurnScreen;
  std::vector<uint16_t> picture((size_t)n * n);
  for (size_t i = 0; i < picture.size(); i++) picture[i] = (uint16_t)(i * 7919);
  float half_turn = hal::turn_wrap(std::round(180.0f / hal::kTurnCaseStepDeg) * hal::kTurnCaseStepDeg);
  for (float angle : {180.0f, -180.0f, half_turn}) {
    const int x1 = 40, x2 = 401, y1 = 210, y2 = 213, width = x2 - x1 + 1;
    std::vector<uint16_t> band((size_t)width * (y2 - y1 + 1));
    hal::turn_band(picture.data(), angle, x1, y1, x2, y2, band.data());
    bool all_match = true;
    for (int y = y1; y <= y2; y++)
      for (int x = x1; x <= x2; x++)
        all_match =
            all_match && band[(size_t)(y - y1) * width + (x - x1)] == picture[(size_t)(n - 1 - y) * n + (n - 1 - x)];
    CHECK(all_match);
  }
}

TEST(screen_turn_changed_area) {
  // A small change in the picture shows up inside the box turned_bounds gives, on even edges.
  hal::TurnArea dirty{200, 50, 219, 59};
  for (float angle : {0.0f, 45.0f, 90.0f, -60.0f}) {
    hal::TurnArea panel = hal::turned_bounds(dirty, angle);
    CHECK_EQ(panel.x1 % 2, 0);
    CHECK_EQ(panel.y1 % 2, 0);
    CHECK_EQ((panel.x2 - panel.x1 + 1) % 2, 0);
    CHECK_EQ((panel.y2 - panel.y1 + 1) % 2, 0);
    // Every panel pixel whose touch lands in the changed area is inside the box.
    for (int y = 0; y < hal::kTurnScreen; y += 3)
      for (int x = 0; x < hal::kTurnScreen; x += 3) {
        int px = x, py = y;
        hal::turn_touch(angle, px, py);
        if (px >= dirty.x1 && px <= dirty.x2 && py >= dirty.y1 && py <= dirty.y2)
          CHECK(x >= panel.x1 && x <= panel.x2 && y >= panel.y1 && y <= panel.y2);
      }
  }
  int x1, x2;
  hal::turn_circle_span(0, 1, x1, x2); // the top of the circle is narrow
  CHECK(x1 > 150 && x2 < 316 && x1 % 2 == 0 && x2 % 2 == 1);
  hal::turn_circle_span(220, 239, x1, x2); // through the middle: the whole width
  CHECK(x1 == 0 && x2 == hal::kTurnScreen - 1);
}

// ------------------------------------------------------------------ the memory card (hal/card_folder.hpp)

TEST(card_names_are_8_3) {
  CHECK(hal::CardFolder::valid_path("PET/SAVE.TXT"));
  CHECK(hal::CardFolder::valid_path("PET/DAYS/202612.TXT"));
  CHECK(hal::CardFolder::valid_path("ASSETS.PAK"));
  CHECK(hal::CardFolder::valid_path("UPDATE"));
  CHECK(!hal::CardFolder::valid_path(""));
  CHECK(!hal::CardFolder::valid_path("/PET/SAVE.TXT")); // not relative
  CHECK(!hal::CardFolder::valid_path("PET/../SAVE.TXT"));
  CHECK(!hal::CardFolder::valid_path("PET/save.txt"));        // capitals only
  CHECK(!hal::CardFolder::valid_path("PET/TOOLONGNAME.TXT")); // more than 8
  CHECK(!hal::CardFolder::valid_path("PET/SAVE.TEXT"));       // more than 3
  CHECK(!hal::CardFolder::valid_path("PET//SAVE.TXT"));
  CHECK(hal::CardFolder::new_name("PET/SAVE.TXT") == "PET/SAVE~.TXT");
  CHECK(hal::CardFolder::new_name("PET/SAVE.BAK") == "PET/SAVE~.BAK"); // not the same as SAVE.TXT's
  CHECK(hal::CardFolder::new_name("PET.D/SAVE") == "PET.D/SAVE~");
  CHECK(hal::CardFolder::new_name("UPDATE/FIRMWARE") == "UPDATE/FIRMWARE.~");
  CHECK(hal::CardFolder::new_name("UPDATE/FIRMWARE.BI") == "UPDATE/FIRMWARE.BI~");
  CHECK(hal::CardFolder::new_name("UPDATE/MANIFEST.TXT") == "UPDATE/MANIFES~.TXT");
  CHECK(!hal::CardFolder::valid_path(hal::CardFolder::new_name("PET/SAVE.TXT"))); // never one of our files
}

TEST(card_files_write_read_and_survive_a_cut) {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "tamagotchi_card_test";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  hal::CardFolder card;
  std::string text;
  CHECK(!card.read("SAVE.TXT", text)); // no card yet
  card.set_root(root.string());
  CHECK(card.make_folder("PET"));
  CHECK(card.make_folder("PET")); // already there is fine
  CHECK(card.write("PET/SAVE.TXT", "first"));
  CHECK(card.write("PET/SAVE.TXT", "second, longer"));
  CHECK(card.read("PET/SAVE.TXT", text) && text == "second, longer");
  CHECK_EQ(card.size("PET/SAVE.TXT"), (int64_t)14);
  CHECK_EQ(card.size("PET/NONE.TXT"), (int64_t)-1);
  CHECK(!std::filesystem::exists(root / "PET" / "SAVE~.TXT")); // nothing left over
  char part[6] = {};
  CHECK(card.read_at("PET/SAVE.TXT", 8, part, 5) && std::string(part) == "longe");
  CHECK(!card.read_at("PET/SAVE.TXT", 10, part, 5)); // past the end
  std::vector<std::string> names = card.list("PET");
  CHECK(names.size() == 1 && names[0] == "SAVE.TXT");
  // The power went between removing the old save and renaming the new one: the complete new one is used.
  std::filesystem::rename(root / "PET" / "SAVE.TXT", root / "PET" / "SAVE~.TXT");
  CHECK(card.read("PET/SAVE.TXT", text) && text == "second, longer");
  CHECK(std::filesystem::exists(root / "PET" / "SAVE.TXT"));
  // A temporary file beside a save is a write cut short: the save stays as it was.
  {
    std::ofstream(root / "PET" / "SAVE~.TXT") << "half";
  }
  CHECK(card.read("PET/SAVE.TXT", text) && text == "second, longer");
  // Nor is it taken by another file of the same stem. The reset test found this: the old save had become SAVE.BAK
  // (removed here) and the new one was still in its temporary file when reading SAVE.BAK picked it up.
  CHECK(card.write("PET/SAVE.BAK", "older"));
  CHECK(card.remove("PET/SAVE.BAK"));
  CHECK(!card.read("PET/SAVE.BAK", text));
  CHECK(std::filesystem::exists(root / "PET" / "SAVE~.TXT"));
  // Removing a file removes its cut-short write too, so a read can't bring that back in its place.
  CHECK(card.remove("PET/SAVE.TXT"));
  CHECK(!std::filesystem::exists(root / "PET" / "SAVE~.TXT"));
  CHECK(!card.read("PET/SAVE.TXT", text));
  CHECK(!card.write("pet/save.txt", "x")); // not an 8.3 name in capitals
  std::filesystem::remove_all(root);
}

// ------------------------------------------------------------------ where the save is kept (save_store.hpp)

// A device for the save store: the mirror and the backup slot in memory, a card if given a folder.
struct StoreTestPlatform : hal::Platform {
  std::string mirror, backup;
  hal::CardFolder folder;
  bool with_card = false;
  pet::Time local_time() override { return 0; }
  void set_brightness(uint8_t) override {}
  void tone(int, int, int) override {}
  void play_clip(const int16_t*, size_t, bool, int) override {}
  void stop_clip() override {}
  const hal::CardFolder* card() override { return with_card ? &folder : nullptr; }
  bool load(std::string& out) override {
    out = mirror;
    return !mirror.empty();
  }
  bool save(const std::string& data) override {
    mirror = data;
    return true;
  }
  bool load_backup(std::string& out) override {
    out = backup;
    return !backup.empty();
  }
  bool save_backup(const std::string& data) override {
    backup = data;
    return true;
  }
};

TEST(save_store_numbers_its_saves) {
  CHECK_EQ(app::stored_number("version 1\nadopted 5\n"), (uint32_t)0);
  std::string text = app::with_stored_number("version 1\nadopted 5\n", 7);
  CHECK(text == "version 1\nadopted 5\nstored 7\n");
  CHECK_EQ(app::stored_number(text), (uint32_t)7);
  CHECK(app::with_stored_number(text, 8) == "version 1\nadopted 5\nstored 8\n"); // replaced, not added
  // The game reads a stored save and writes its own text without the line.
  Game g = fresh();
  Game h;
  CHECK(h.deserialize(app::with_stored_number(g.serialize(), 3)));
  CHECK(h.serialize() == g.serialize());
}

TEST(save_store_keeps_the_newest_save_on_the_card_and_the_mirror) {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "tamagotchi_store_test";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  StoreTestPlatform device;
  device.mirror = "version 1\nadopted 1\n"; // a save from before the card: no "stored" line
  device.folder.set_root(root.string());
  device.with_card = true;

  app::SaveStore store;
  store.start(device);
  std::string text;
  CHECK(store.load(text) && text == device.mirror); // nothing on the card yet: the mirror
  pet::Time now = make_time(2026, 12, 23, 10, 0);
  store.save("version 1\nadopted 2\n", now);
  store.save("version 1\nadopted 3\n", now + 60);
  std::string on_card, older;
  CHECK(device.folder.read(app::kSavePath, on_card) && on_card == "version 1\nadopted 3\nstored 2\n");
  CHECK(device.folder.read(app::kSaveOldPath, older) && older == "version 1\nadopted 2\nstored 1\n");
  CHECK(device.mirror == on_card);
  CHECK(device.folder.size("PET/SNAP/1223.TXT") > 0); // today's snapshot

  // The card was out for a while: the mirror went on, and is newer than the card when it comes back.
  device.with_card = false;
  store.save("version 1\nadopted 4\n", now + 120);
  device.with_card = true;
  app::SaveStore later;
  later.start(device);
  CHECK(later.load(text) && text == "version 1\nadopted 4\nstored 3\n");
  CHECK(std::string(later.loaded_from()) == "the device's mirror");
  later.save("version 1\nadopted 5\n", now + 180); // counts on from the newest
  CHECK(device.folder.read(app::kSavePath, on_card) && app::stored_number(on_card) == 4);

  // A save too big for the mirror goes only to the card; loading still finds the newest, on the card.
  std::string big = "version 1\n" + std::string(app::kMirrorMaxBytes, 'x') + "\n";
  later.save(big, now + 240);
  CHECK(app::stored_number(device.mirror) == 4);
  app::SaveStore again;
  again.start(device);
  CHECK(again.load(text) && app::stored_number(text) == 5 && std::string(again.loaded_from()) == "the card");

  // The backup slot: kept on both.
  CHECK(again.save_backup("version 99\n"));
  CHECK(device.backup == "version 99\n" && device.folder.size(app::kBackupPath) > 0);
  device.backup.clear();
  CHECK(again.load_backup(text) && text == "version 99\n");
  std::filesystem::remove_all(root);
}

TEST(save_store_adds_forgotten_days_to_the_archive) {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "tamagotchi_days_test";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  StoreTestPlatform device;
  device.folder.set_root(root.string());
  device.with_card = true;
  app::SaveStore store;
  store.start(device);
  pet::Time now = make_time(2026, 12, 24, 10, 0);
  store.save("version 2\n", now, "day 1 a\n");
  store.save("version 2\n", now + 60); // nothing forgotten: nothing added
  store.save("version 2\n", now + 120, "day 2 b\nearned 2 glass 1 1\n");
  std::string archive;
  CHECK(device.folder.read(app::kDayArchivePath, archive) && archive == "day 1 a\nday 2 b\nearned 2 glass 1 1\n");
  std::filesystem::remove_all(root);
}

TEST(save_store_keeps_30_days_of_snapshots) {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "tamagotchi_snap_test";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  StoreTestPlatform device;
  device.folder.set_root(root.string());
  device.with_card = true;
  app::SaveStore store;
  store.start(device);
  pet::Time first = make_time(2026, 11, 20, 12, 0);
  for (int day = 0; day <= 31; day++) store.save("version 1\n", first + (pet::Time)day * kDay);
  CHECK(device.folder.size("PET/SNAP/1120.TXT") < 0); // 31 days old: gone
  CHECK(device.folder.size("PET/SNAP/1121.TXT") < 0); // 30 days old: gone
  CHECK(device.folder.size("PET/SNAP/1122.TXT") > 0); // 29 days old: kept
  CHECK(device.folder.size("PET/SNAP/1221.TXT") > 0); // today
  CHECK(app::SaveStore::snapshot_path(first) == "PET/SNAP/1120.TXT");
  std::filesystem::remove_all(root);
}

// ------------------------------------------------------------------ undo is exact (Economy/Overhaul_plan.md, phase 0)

TEST(undo_and_redo_never_earns_anything) {
  // The old exploit: earn a level, spend the coins, undo everything (the coins stayed at 0 and the level stayed),
  // then redo it all for a second level-up. Now the undo takes the level back, and the coins below 0 if need be.
  Game g = fresh(at(0, 8));
  g.state.wallet.coins = 60;
  int d = day_of(at(0, 8));
  std::vector<int> ids;
  for (int i = 0; i < 7; i++) ids.push_back(g.add_task("Task " + std::to_string(i), d, -1));
  for (int id : ids) g.complete_task(id, at(0, 10)); // 105 XP: level 2, and 21 coins
  CHECK_EQ(g.level(), 2);
  int coins_after = g.state.wallet.coins, xp_after = g.xp_in_level();
  int item = -1;
  for (int i = 0; i < kCatalogCount; i++)
    if (g.item_unlocked(i) && !g.owns_item(i) && g.can_afford(g.item_price(i))) item = i;
  CHECK(item >= 0);
  CHECK(g.buy_item(item, at(0, 11)));
  int price = g.item_price(item).coins;
  for (int id : ids) g.undo_task(id, at(0, 12));
  CHECK_EQ(g.level(), 1);
  CHECK_EQ(g.xp_in_level(), 0);
  CHECK_EQ(g.state.wallet.coins, 60 - price); // below 0: the spent coins are owed
  CHECK(g.state.wallet.coins < 0);
  for (int i = 0; i < 4; i++) CHECK(!g.buy_item(i, at(0, 12))); // the shop waits
  for (int id : ids) g.complete_task(id, at(0, 13));
  CHECK_EQ(g.level(), 2);
  CHECK_EQ(g.xp_in_level(), xp_after);
  CHECK_EQ(g.state.wallet.coins, coins_after - price); // exactly as before the undo: nothing gained
}

TEST(task_rewards_stop_at_the_daily_cap) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 8));
  only_tasks_pay(g, d);
  std::vector<int> ids;
  for (int i = 0; i < balance::kTaskRewardsPerDay + 2; i++) ids.push_back(g.add_task("Task", d, -1));
  int coins_before = g.state.wallet.coins;
  auto total_xp = [&] { // XP across levels (level 2 costs 100, level 3 costs 200)
    int xp = g.xp_in_level();
    for (int level = 1; level < g.level(); level++) xp += balance::kXpPerLevelStep * level;
    return xp;
  };
  for (int i = 0; i < balance::kTaskRewardsPerDay; i++) g.complete_task(ids[i], at(0, 10));
  int xp_at_cap = total_xp(), coins_at_cap = g.state.wallet.coins;
  CHECK_EQ(xp_at_cap, balance::kTaskRewardsPerDay * balance::kRewardTask.xp);
  CHECK(coins_at_cap > coins_before);
  g.complete_task(ids[balance::kTaskRewardsPerDay], at(0, 11)); // past the cap: counts, doesn't pay
  g.complete_task(ids[balance::kTaskRewardsPerDay + 1], at(0, 11));
  CHECK_EQ(g.day(d).tasks_done, balance::kTaskRewardsPerDay + 2);
  CHECK_EQ(total_xp(), xp_at_cap);
  CHECK_EQ(g.state.wallet.coins, coins_at_cap);
  g.undo_task(ids[0], at(0, 12)); // any task: the two unpaid ones are given back first
  g.undo_task(ids[1], at(0, 12));
  CHECK_EQ(total_xp(), xp_at_cap);
  g.undo_task(ids[2], at(0, 12)); // now one that was paid
  CHECK_EQ(total_xp(), xp_at_cap - balance::kRewardTask.xp);
}

TEST(undo_takes_back_quests_and_perfect_day) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 8));
  perfect_day(g, 0);
  CHECK(g.day(d).perfect);
  CHECK(g.day(d).perfect_coins > 0);
  // Undo everything: every glass, the vitamin, the task (the activity has no undo, so its share stays).
  int task = g.state.tasks.back().id;
  while (g.undo_drink(at(0, 20))) {
  }
  g.undo_vitamin(0, at(0, 20));
  g.undo_task(task, at(0, 20));
  CHECK(!g.day(d).perfect);
  CHECK_EQ(g.day(d).perfect_coins, 0);
  for (const Quest& quest : g.quests(at(0, 20)))
    CHECK(!quest.done || quest.kind == 3 || quest.kind == 4); // only the activity quests can still hold
  // Do it all again: the same Perfect Day, not a second one on top.
  int coins_once = g.state.wallet.coins, level_once = g.level(), xp_once = g.xp_in_level();
  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(0, 21));
  g.take_vitamin(0, at(0, 21));
  g.complete_task(task, at(0, 21));
  CHECK(g.day(d).perfect);
  for (int i = 0; i < g.state.water_goal; i++) g.undo_drink(at(0, 22));
  g.undo_vitamin(0, at(0, 22));
  g.undo_task(task, at(0, 22));
  CHECK_EQ(g.state.wallet.coins, coins_once);
  CHECK_EQ(g.level(), level_once);
  CHECK_EQ(g.xp_in_level(), xp_once);
}

TEST(an_empty_task_list_is_not_a_goal_met) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 8));
  CHECK(!g.day_summary(d).tasks);
  int id = g.add_task("Post the letter", d, -1);
  CHECK(!g.day_summary(d).tasks);
  g.complete_task(id, at(0, 9));
  CHECK(g.day_summary(d).tasks);
  // A task with no day, done today, counts as today's.
  Game h = fresh(at(0, 8));
  h.complete_task(h.add_task("Anytime", -1, -1), at(0, 9));
  CHECK(h.day_summary(d).tasks);
}

// ------------------------------------------------------------------ the economy (features/economy.cpp)

TEST(sources_table_is_whole) {
  for (int i = 0; i < kSourceCount; i++) {
    CHECK((int)balance::kSources[i].source == i);
    for (int j = 0; j < i; j++) CHECK(std::string(balance::kSources[i].key) != balance::kSources[j].key);
    CHECK(std::string(balance::kSources[i].key).find(' ') == std::string::npos); // saved as one word
  }
}

TEST(levels_come_from_all_the_xp) {
  CHECK_EQ(xp_to_reach(1), 0);
  CHECK_EQ(xp_to_reach(2), 100);
  CHECK_EQ(xp_to_reach(3), 300);
  CHECK_EQ(level_for_xp(0), 1);
  CHECK_EQ(level_for_xp(99), 1);
  CHECK_EQ(level_for_xp(100), 2);
  CHECK_EQ(level_for_xp(299), 2);
  CHECK_EQ(level_for_xp(300), 3);
  Game g = fresh();
  g.state.wallet.xp_total = 350;
  CHECK_EQ(g.level(), 3);
  CHECK_EQ(g.xp_in_level(), 50);
  CHECK_EQ(g.xp_for_next_level(), 300);
}

TEST(earning_is_counted_by_source) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 8));
  g.take_events();
  g.drink(at(0, 9));
  g.take_vitamin(0, at(0, 9));
  const DayEarnings& earned = g.day(d).earned;
  CHECK_EQ(earned.times[(int)Source::Glass], 1);
  CHECK_EQ(earned.coins[(int)Source::Glass], balance::kRewardGlass.coins);
  CHECK_EQ(earned.times[(int)Source::Vitamin], 1);
  int glass_events = 0;
  for (const Event& e : g.take_events())
    if (e.type == EventType::Earned && e.value == (int)Source::Glass) {
      glass_events++;
      CHECK(e.payout == balance::kRewardGlass);
    }
  CHECK_EQ(glass_events, 1);
  g.undo_drink(at(0, 10));
  CHECK_EQ(g.day(d).earned.times[(int)Source::Glass], 0);
  CHECK_EQ(g.day(d).earned.coins[(int)Source::Glass], 0);
  // The counts are saved by the sources' names, and come back.
  g.drink(at(0, 11));
  Game h;
  CHECK(h.deserialize(g.serialize()));
  CHECK_EQ(h.day(d).earned.times[(int)Source::Glass], 1);
  CHECK_EQ(h.day(d).earned.coins[(int)Source::Vitamin], balance::kRewardVitamin.coins);
  CHECK(h.serialize() == g.serialize());
  // A name this firmware doesn't know is skipped.
  std::string text = g.serialize() + "earned " + std::to_string(d) + " moon_dust 3 7 glass 2 2\n";
  Game k;
  CHECK(k.deserialize(text));
  CHECK_EQ(k.day(d).earned.times[(int)Source::Glass], 2);
}

TEST(a_level_lost_to_an_undo_comes_back_with_its_bonus) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 8));
  g.state.wallet.xp_total = xp_to_reach(2) - 2; // two XP short of level 2
  int coins = g.state.wallet.coins;
  g.take_events();
  g.drink(at(0, 9)); // +5 XP: level 2
  CHECK_EQ(g.level(), 2);
  CHECK_EQ(g.state.wallet.coins, coins + balance::kRewardGlass.coins); // levels pay no coins
  CHECK(has_event(g.take_events(), EventType::LevelUp));
  CHECK_EQ(g.day(d).earned.times[(int)Source::LevelUp], 1);
  g.undo_drink(at(0, 9));
  CHECK_EQ(g.level(), 1);
  CHECK_EQ(g.state.wallet.coins, coins);
  CHECK_EQ(g.day(d).earned.times[(int)Source::LevelUp], 0);
  // Every 5th level pays a star, and an undo takes it back.
  g.state.wallet.xp_total = xp_to_reach(5) - 2;
  int stars = g.state.wallet.stars;
  g.drink(at(0, 10));
  CHECK_EQ(g.level(), 5);
  CHECK_EQ(g.state.wallet.stars, stars + 1);
  g.undo_drink(at(0, 10));
  CHECK_EQ(g.state.wallet.stars, stars);
}

TEST(habit_coins_past_the_soft_cap_pay_half) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 8));
  // Tasks pay 3 coins; with 199 coins of habits already today, the next task pays 1 (up to 200) + 1 (half of 2).
  only_tasks_pay(g, d);
  g.state.days[d].habit_coins = balance::kSoftCapCoins - 1;
  int coins = g.state.wallet.coins;
  int id = g.add_task("One", d, -1);
  g.complete_task(id, at(0, 9));
  CHECK_EQ(g.state.wallet.coins, coins + 2);
  CHECK_EQ(g.day(d).habit_coins, balance::kSoftCapCoins + 2);
  g.complete_task(g.add_task("Two", d, -1), at(0, 9)); // all past the cap: 3 coins pay 1
  CHECK_EQ(g.state.wallet.coins, coins + 3);
  g.undo_task(id, at(0, 9)); // an undo pays back what the same coins pay now, so a redo earns it back exactly
  CHECK_EQ(g.state.wallet.coins, coins + 2);
  g.complete_task(id, at(0, 9));
  CHECK_EQ(g.state.wallet.coins, coins + 3);
  // Quests and Perfect Day are not habits: they pay in full.
  for (const Task& task : g.state.tasks)
    if (task.done_day == -1) g.complete_task(task.id, at(0, 9)); // only_tasks_pay's open task
  int before = g.state.wallet.coins;
  perfect_day(g, 0);
  CHECK(g.day(d).perfect);
  CHECK(g.state.wallet.coins - before >= balance::kRewardPerfectDay.coins);
}

TEST(perfect_day_pays_a_star) {
  Game g = fresh(at(0, 8));
  int stars = g.state.wallet.stars;
  perfect_day(g, 0);
  CHECK_EQ(g.state.wallet.stars, stars + balance::kRewardPerfectDay.stars);
  CHECK_EQ(g.day(day_of(at(0, 9))).perfect_coins, balance::kRewardPerfectDay.coins);
}

// ------------------------------------------------------------------ updates from the memory card

TEST(sha256_matches_the_standard) {
  hal::Sha256 empty;
  CHECK(empty.hex() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  hal::Sha256 abc;
  abc.add("abc", 3);
  CHECK(abc.hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  // Two blocks, added a piece at a time across the block edge.
  std::string text = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
  hal::Sha256 pieces;
  for (char c : text) pieces.add(&c, 1);
  CHECK(pieces.hex() == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  hal::Sha256 million; // a million 'a's: many blocks
  std::string block(1000, 'a');
  for (int i = 0; i < 1000; i++) million.add(block.data(), block.size());
  CHECK(million.hex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(sha512_matches_the_standard) {
  auto hex = [](const uint8_t* bytes) {
    std::string out;
    char digits[3];
    for (int i = 0; i < 64; i++) {
      std::snprintf(digits, sizeof digits, "%02x", bytes[i]);
      out += digits;
    }
    return out;
  };
  uint8_t digest[64];
  hal::Sha512 abc;
  abc.add("abc", 3);
  abc.finish(digest);
  CHECK(hex(digest) ==
        "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a2192992a274fc1a836ba3c23a3feebbd"
        "454d4423643ce80e2a9ac94fa54ca49f");
  hal::Sha512 empty;
  empty.finish(digest);
  CHECK(hex(digest) ==
        "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce47d0d13c5d85f2b0ff8318d2877eec2f"
        "63b931bd47417a81a538327af927da3e");
  hal::Sha512 pieces; // two blocks, a byte at a time
  std::string text =
      "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrst"
      "nopqrstu";
  for (char c : text) pieces.add(&c, 1);
  pieces.finish(digest);
  CHECK(hex(digest) ==
        "8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018501d289e4900f7e4331b99dec4b5433a"
        "c7d329eeb6dd26545e96e55b874be909");
}

std::vector<uint8_t> from_hex(const std::string& text) {
  std::vector<uint8_t> bytes;
  for (size_t i = 0; i + 1 < text.size(); i += 2) bytes.push_back((uint8_t)std::stoi(text.substr(i, 2), nullptr, 16));
  return bytes;
}

std::string to_hex(const uint8_t* bytes, size_t size) {
  std::string out;
  char digits[3];
  for (size_t i = 0; i < size; i++) {
    std::snprintf(digits, sizeof digits, "%02x", bytes[i]);
    out += digits;
  }
  return out;
}

TEST(ed25519_matches_the_standard) {
  // RFC 8032, section 7.1, tests 1 and 2.
  std::vector<uint8_t> seed = from_hex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60");
  uint8_t key[32], signature[64];
  hal::ed25519::public_key(seed.data(), key);
  CHECK(to_hex(key, 32) == "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
  hal::ed25519::sign(seed.data(), "", 0, signature);
  CHECK(to_hex(signature, 64) ==
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e3970"
        "1cf9b46bd25bf5f0595bbe24655141438e7a100b");
  CHECK(hal::ed25519::verify(signature, "", 0, key));
  seed = from_hex("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb");
  std::vector<uint8_t> message = {0x72};
  hal::ed25519::public_key(seed.data(), key);
  CHECK(to_hex(key, 32) == "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
  hal::ed25519::sign(seed.data(), message.data(), 1, signature);
  CHECK(to_hex(signature, 64) ==
        "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613"
        "d0f11d8c387b2eaeb4302aeeb00d291612bb0c00");
  CHECK(hal::ed25519::verify(signature, message.data(), 1, key));
  // Any change is caught: in the message, the signature or the key.
  message[0] ^= 1;
  CHECK(!hal::ed25519::verify(signature, message.data(), 1, key));
  message[0] ^= 1;
  signature[10] ^= 4;
  CHECK(!hal::ed25519::verify(signature, message.data(), 1, key));
  signature[10] ^= 4;
  key[3] ^= 1;
  CHECK(!hal::ed25519::verify(signature, message.data(), 1, key));
}

// The tests' signing key (tests/update_test_key.txt), which the desktop builds trust.
std::vector<uint8_t> test_key() {
  std::ifstream in(TEST_KEY_FILE);
  std::string text;
  in >> text;
  return from_hex(text);
}

// The manifest as make_update.py writes it: its lines, then their signature (by the tests' key unless given one).
std::string signed_manifest(const hal::UpdateManifest& m, std::vector<uint8_t> seed = test_key()) {
  std::string text = m.text();
  uint8_t signature[64];
  hal::ed25519::sign(seed.data(), text.data(), text.size(), signature);
  return text + "signature " + to_hex(signature, 64) + "\n";
}

TEST(update_manifests_must_be_signed_by_us_and_newer) {
  hal::UpdateManifest m;
  CHECK(m.parse("version v2\nfirmware " + std::string(64, 'a') + " 1000\nsave 1\nserial 500\n"));
  CHECK(!m.signed_ok()); // no signature
  std::string text = signed_manifest(m);
  hal::UpdateManifest read;
  CHECK(read.parse(text) && read.signed_ok() && read.serial == 500);
  CHECK(read.parse(text + "firmware " + std::string(64, 'b') + " 5\n") && read.signed_ok()); // after it: not read
  CHECK(read.firmware_sha == std::string(64, 'a'));
  std::string changed = text;
  changed.replace(changed.find("1000"), 4, "1001");
  CHECK(read.parse(changed) && !read.signed_ok()); // a line changed after signing
  std::vector<uint8_t> stranger(32, 7);
  CHECK(read.parse(signed_manifest(m, stranger)) && !read.signed_ok()); // signed, but not by a key we trust
  hal::UpdateManifest unserialed = m;
  unserialed.serial = 0;
  CHECK(read.parse(signed_manifest(unserialed)) && !read.signed_ok());

  std::string why;
  CHECK(read.parse(text));
  CHECK(hal::update_allowed(read, "v1", 1, 0, why));
  CHECK(hal::update_allowed(read, "v1", 1, 499, why));
  CHECK(!hal::update_allowed(read, "v1", 1, 500, why) && why.find("older") != std::string::npos);
  CHECK(!hal::update_allowed(read, "v2", 1, 0, why) && why.find("running") != std::string::npos);
  CHECK(!hal::update_allowed(read, "v1", 2, 0, why) && why.find("save") != std::string::npos);
  CHECK(read.parse(changed) && !hal::update_allowed(read, "v1", 1, 0, why) && why.find("signed") != std::string::npos);
}

TEST(update_manifest_reads_what_it_writes) {
  std::string sha(64, 'a');
  hal::UpdateManifest m;
  CHECK(m.parse("version 1a2b3c4\nfirmware " + sha + " 1000\nsave 1\nsomething new 5\n"));
  CHECK(m.version == "1a2b3c4" && m.firmware_bytes == 1000 && m.assets_sha.empty() && m.save_version == 1);
  m.assets_sha = std::string(64, 'b');
  m.assets_bytes = 2000;
  hal::UpdateManifest again;
  CHECK(again.parse(m.text()));
  CHECK(again.assets_sha == m.assets_sha && again.assets_bytes == 2000 && again.firmware_sha == sha);
  hal::UpdateManifest bad;
  CHECK(!bad.parse("version 1\nsave 1\n"));                                        // no firmware
  CHECK(!bad.parse("version 1\nfirmware abc 1000\nsave 1\n"));                     // not a SHA-256
  CHECK(!bad.parse("version 1\nfirmware " + sha + " 0\nsave 1\n"));                // no bytes
  CHECK(!bad.parse("firmware " + sha + " 10\nsave 1\n"));                          // no version
  CHECK(!bad.parse("version 1\nfirmware " + sha + " 10\nassets xyz 5\nsave 1\n")); // a broken assets line
}

TEST(release_notes_cover_every_release_skipped) {
  const std::vector<hal::Release> all = {{"v1.10.0", {"d"}}, {"v1.2.0", {"c"}}, {"v1.0.1", {"b"}}, {"v1.0.0", {"a"}}};
  auto since = [&](const char* before, const char* running) {
    std::string versions;
    for (const hal::Release& release : hal::releases_since(all, before, running)) versions += release.version + " ";
    return versions;
  };
  CHECK(since("v1.0.0", "v1.10.0") == "v1.10.0 v1.2.0 v1.0.1 "); // compared as numbers, not as text
  CHECK(since("v1.0.1", "v1.2.0") == "v1.2.0 ");                 // nothing newer than the one running
  CHECK(since("v1.0.1-3-g1a2b3c4", "v1.2.0") == "v1.2.0 ");      // from a build made after v1.0.1
  CHECK(since("1a2b3c4", "v1.2.0") == "v1.2.0 ");                // from who knows when: only its own
  CHECK(since("", "v1.2.0").empty());
  CHECK(since("v1.2.0", "v1.2.0").empty());
  CHECK(since("v1.2.0", "v1.0.1").empty()); // rolled back
  CHECK(since("v1.0.0", "v1.2.0-1-g1a2b3c4").empty());
  CHECK(since("v1.0.0", "sim").empty());
  CHECK(!hal::version_number("v1.0") && !hal::version_number("v1.0.1x") && !hal::version_number(""));
}

TEST(the_version_before_comes_from_the_update_log) {
  std::string log = "installed v1.0.1 over v1.0.0\nv1.0.1 passed its trial\ninstalled v1.0.2 over v1.0.1\n";
  CHECK(hal::version_before(log, "v1.0.2") == "v1.0.1");
  CHECK(hal::version_before(log, "v1.0.1").empty()); // the last update was rolled back
  CHECK(hal::version_before("v2 downloaded from http://x/\n", "v2").empty());
  CHECK(hal::version_before("", "v1.0.2").empty());
}

TEST(update_is_offered_only_when_it_fits) {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "tamagotchi_update_test";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  hal::CardFolder card;
  card.set_root(root.string());
  CHECK(card.make_folder("UPDATE"));
  std::string firmware(40000, 'f'), pack(5000, 'p');
  for (size_t i = 0; i < firmware.size(); i++) firmware[i] = (char)(i * 7);
  hal::Sha256 fsha, psha;
  fsha.add(firmware.data(), firmware.size());
  psha.add(pack.data(), pack.size());
  hal::UpdateManifest m;
  m.version = "new";
  m.firmware_sha = fsha.hex();
  m.firmware_bytes = firmware.size();
  m.assets_sha = psha.hex();
  m.assets_bytes = pack.size();
  m.save_version = 2;
  m.serial = 1000;
  hal::UpdateManifest found;
  CHECK(!hal::find_update(card, "old", 1, found)); // nothing on the card
  CHECK(card.write(hal::kUpdateManifest, m.text()));
  std::string why;
  CHECK(!hal::find_update(card, "old", 1, found, &why) && why.find("signed") != std::string::npos);
  CHECK(card.write(hal::kUpdateManifest, signed_manifest(m)));
  CHECK(hal::find_update(card, "old", 1, found) && found.version == "new");
  CHECK(hal::find_update(card, "old", 2, found));
  CHECK(!hal::find_update(card, "new", 1, found)); // already running it
  CHECK(!hal::find_update(card, "old", 3, found)); // it can't read today's save
  CHECK(card.make_folder("PET") && card.write(hal::kInstalledSerial, "1000\n"));
  CHECK(!hal::find_update(card, "old", 1, found, &why) && why.find("older") != std::string::npos);
  CHECK(card.remove(hal::kInstalledSerial));
  // The files: missing, then right, then one damaged.
  std::vector<uint8_t> buffer(4096); // smaller than the files: read in pieces
  CHECK(!hal::check_update_files(card, m, buffer, why) && why.find("FIRMWARE.BIN") != std::string::npos);
  CHECK(card.write(hal::kUpdateFirmware, firmware));
  CHECK(card.write(hal::kUpdateAssets, pack));
  CHECK(hal::check_update_files(card, m, buffer, why));
  uint64_t last = 0;
  CHECK(hal::card_file_sha(card, hal::kUpdateFirmware, firmware.size(), buffer, [&](uint64_t at) { last = at; }) ==
        m.firmware_sha);
  CHECK_EQ(last, (uint64_t)firmware.size());
  pack[100] = 'x';
  CHECK(card.write(hal::kUpdateAssets, pack));
  CHECK(!hal::check_update_files(card, m, buffer, why) && why.find("damaged") != std::string::npos);
  m.assets_sha.clear(); // an update without an asset pack doesn't look at it
  m.assets_bytes = 0;
  CHECK(hal::check_update_files(card, m, buffer, why));
  std::filesystem::remove_all(root);
}

// A pretend server for the download tests: files by name, sent in small pieces from where it is asked to start. Each
// entry of breaks cuts one fetch off after that many bytes, as a dropped Wi-Fi connection would.
struct FakeServer {
  std::map<std::string, std::string> files;
  std::vector<uint64_t> breaks;
  std::vector<std::pair<std::string, uint64_t>> asked; // name, from

  hal::DownloadSteps steps() {
    hal::DownloadSteps steps;
    steps.fetch = [this](const std::string& name, uint64_t from, const hal::DownloadPiece& piece, std::string& why) {
      asked.push_back({name, from});
      auto it = files.find(name);
      if (it == files.end()) {
        why = name + ": the server said 404";
        return false;
      }
      uint64_t limit = UINT64_MAX;
      if (!breaks.empty()) {
        limit = breaks.front();
        breaks.erase(breaks.begin());
      }
      const std::string& file = it->second;
      for (uint64_t at = from, sent = 0; at < file.size(); at += 1000) {
        size_t size = (size_t)std::min<uint64_t>(1000, file.size() - at);
        if (sent + size > limit) {
          why = name + ": the connection broke";
          return false;
        }
        if (!piece((const uint8_t*)file.data() + at, size)) return false;
        sent += size;
      }
      return true;
    };
    steps.on_card = [](const std::function<void()>& job) { job(); };
    return steps;
  }
};

std::string sha_of(const std::string& data) {
  hal::Sha256 sha;
  sha.add(data.data(), data.size());
  return sha.hex();
}

TEST(card_files_grow_a_piece_at_a_time) {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "tamagotchi_append_test";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  hal::CardFolder card;
  card.set_root(root.string());
  CHECK(card.append("PART.BIN", "abc", 3));
  CHECK(card.append("PART.BIN", "def", 3));
  std::string text;
  CHECK(card.read("PART.BIN", text) && text == "abcdef");
  CHECK(!card.append("not valid.bin", "x", 1));
  std::filesystem::remove_all(root);
}

TEST(an_update_downloads_onto_the_card_and_goes_on_after_a_break) {
  std::filesystem::path root = std::filesystem::temp_directory_path() / "tamagotchi_download_test";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(root);
  hal::CardFolder card;
  card.set_root(root.string());
  std::string firmware(400000, 'f'), pack(150000, 'p');
  for (size_t i = 0; i < firmware.size(); i++) firmware[i] = (char)(i * 7 + i / 1000);
  hal::UpdateManifest m;
  m.version = "new";
  m.firmware_sha = sha_of(firmware);
  m.firmware_bytes = firmware.size();
  m.assets_sha = sha_of(pack);
  m.assets_bytes = pack.size();
  m.save_version = 2;
  m.serial = 1000;
  FakeServer server;
  server.files = {{"MANIFEST.TXT", signed_manifest(m)}, {"FIRMWARE.BIN", firmware}, {"ASSETS.PAK", pack}};
  std::string why, text;

  // Not fetched: the version running, one that can't read today's save, one not signed by us, one older than the
  // last update installed. Only the manifest is asked for.
  CHECK(hal::download_update(card, "new", 1, server.steps(), why) == hal::DownloadResult::NotNeeded);
  CHECK(hal::download_update(card, "old", 3, server.steps(), why) == hal::DownloadResult::Refused);
  server.files["MANIFEST.TXT"] = m.text() + "signature " + std::string(128, '0') + "\n";
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Refused);
  CHECK(why.find("signed") != std::string::npos);
  server.files["MANIFEST.TXT"] = signed_manifest(m);
  CHECK(card.make_folder("PET") && card.write(hal::kInstalledSerial, "1000\n"));
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Refused);
  CHECK(card.remove(hal::kInstalledSerial));
  CHECK_EQ(server.asked.size(), (size_t)4);
  CHECK(card.size("UPDATE/WANTED.TXT") < 0);

  // Two breaks in the firmware: each try goes on from what is on the card.
  server.asked.clear();
  server.breaks = {UINT64_MAX, 150000, 30000};
  int last_percent = -1;
  hal::DownloadSteps steps = server.steps();
  steps.progress = [&](int percent) { last_percent = percent; };
  CHECK(hal::download_update(card, "old", 2, steps, why) == hal::DownloadResult::Downloaded);
  CHECK_EQ(last_percent, 100);
  CHECK(card.read(hal::kUpdateFirmware, text) && text == firmware);
  CHECK(card.read(hal::kUpdateAssets, text) && text == pack);
  CHECK(card.read(hal::kUpdateManifest, text) && text == signed_manifest(m)); // exactly as it came
  CHECK(card.size(hal::kUpdateWanted) < 0);
  CHECK_EQ(server.asked.size(), (size_t)5); // the manifest, the firmware three times, the pack
  CHECK(server.asked[2].second == 150000 && server.asked[3].second == 180000);
  hal::UpdateManifest found;
  CHECK(hal::find_update(card, "old", 2, found) && found.version == "new");
  std::vector<uint8_t> buffer(4096);
  CHECK(hal::check_update_files(card, found, buffer, why));
  // The same update again: nothing to fetch.
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::AlreadyHere);

  // A newer one, cut off for good part-way: nothing is offered, and the next download goes on where it stopped.
  m.version = "newer";
  firmware[5] = 'x';
  m.firmware_sha = sha_of(firmware);
  server.files["MANIFEST.TXT"] = signed_manifest(m);
  server.files["FIRMWARE.BIN"] = firmware;
  server.breaks = {UINT64_MAX, 20000, 20000, 20000, 20000, 20000};
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Failed);
  CHECK(why.find("broke") != std::string::npos);
  CHECK(!hal::find_update(card, "old", 2, found));                 // the old manifest is gone
  CHECK_EQ(card.size(hal::kUpdateFirmware), (int64_t)(5 * 20000)); // what arrived is kept
  server.asked.clear();
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Downloaded);
  CHECK(server.asked[1].first == "FIRMWARE.BIN" && server.asked[1].second == 100000);
  CHECK(card.read(hal::kUpdateFirmware, text) && text == firmware);
  CHECK(hal::find_update(card, "old", 2, found) && found.version == "newer");

  // Another update throws away the half-fetched files of the last (the pack is fetched again whole).
  m.version = "newest";
  server.files["MANIFEST.TXT"] = signed_manifest(m);
  server.asked.clear();
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Downloaded);
  CHECK(server.asked[1].second == 0 && server.asked[2].first == "ASSETS.PAK" && server.asked[2].second == 0);

  // Damaged on the way: not kept, not offered.
  m.version = "broken";
  server.files["MANIFEST.TXT"] = signed_manifest(m);
  server.files["ASSETS.PAK"] = std::string(pack.size(), 'q');
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Failed);
  CHECK(why.find("damaged") != std::string::npos);
  CHECK(card.size(hal::kUpdateAssets) < 0 && !hal::find_update(card, "old", 2, found));
  // Longer than its manifest says: stopped as soon as it is.
  server.files["ASSETS.PAK"] = pack + "extra";
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Failed);
  CHECK(why.find("size") != std::string::npos);
  // No manifest, or nonsense in it.
  server.files["MANIFEST.TXT"] = "hello";
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Failed);
  server.files.erase("MANIFEST.TXT");
  CHECK(hal::download_update(card, "old", 2, server.steps(), why) == hal::DownloadResult::Failed);
  CHECK(why.find("404") != std::string::npos);
  std::filesystem::remove_all(root);
}

// ------------------------------------------------------------------ phase 5: challenge

int quest_kind_named(const char* text) {
  for (int kind = 0; kind < 32; kind++)
    if (std::string(quest_text(kind)) == text) return kind;
  return -1;
}

TEST(the_boss_adapts_to_the_last_weeks) {
  Game g = fresh(at(0, 8));                           // a Friday
  CHECK_EQ(g.state.boss.max_hp, balance::kBossMinHp); // no past weeks yet
  CHECK_EQ(g.state.boss.tier, 1);
  // The median of the last three weeks: one unusual week is ignored.
  Boss& boss = g.state.boss;
  boss.past_damage[0] = 3000, boss.past_damage[1] = 1000, boss.past_damage[2] = 5000;
  boss.damage = 2000;
  boss.hp = 0; // beaten: the tier goes up
  boss.tier = 2;
  g.tick(at(3, 8)); // Monday
  CHECK_EQ(g.state.boss.tier, 3);
  CHECK_EQ(g.state.boss.past_damage[0], 2000);
  CHECK_EQ(g.state.boss.past_damage[2], 1000);
  // The weeks are now 2000, 3000 and 1000 (5000 has dropped out): the median is 2000.
  CHECK_EQ(g.state.boss.max_hp, 2000 * balance::kBossHpPercent / 100 * (100 + 2 * balance::kBossTierPercent) / 100);
  // A boss that gets away lowers the tier; a week with no boss counts as no damage.
  g.tick(at(17, 8)); // two weeks later
  CHECK_EQ(g.state.boss.tier, 2);
  CHECK_EQ(g.state.boss.past_damage[0], 0);
  CHECK_EQ(g.state.boss.past_damage[1], 0);
  CHECK_EQ(g.state.boss.max_hp, balance::kBossMinHp * (100 + balance::kBossTierPercent) / 100);
  // Never past the top tier, never below 1.
  g.state.boss.tier = balance::kBossMaxTier;
  g.state.boss.hp = 0;
  g.tick(at(24, 8));
  CHECK_EQ(g.state.boss.tier, balance::kBossMaxTier);
  g.tick(at(31, 8));
  g.tick(at(38, 8));
  g.tick(at(45, 8));
  g.tick(at(52, 8));
  g.tick(at(59, 8));
  CHECK_EQ(g.state.boss.tier, 1);
}

TEST(a_poor_day_heals_the_boss) {
  Game g = fresh(at(3, 8)); // a Monday
  int max = g.state.boss.max_hp;
  g.state.boss.hp = max / 2;
  g.tick(at(4, 8)); // Monday had no goals met
  CHECK_EQ(g.state.boss.hp, max / 2 + max * balance::kBossHealPercent / 100);
  // A good day doesn't.
  int hp = g.state.boss.hp;
  perfect_day(g, 4);
  hp = g.state.boss.hp;
  g.tick(at(5, 8));
  CHECK_EQ(g.state.boss.hp, hp);
  // Nor a day away.
  g.start_away(1, at(5, 9));
  g.tick(at(6, 8));
  CHECK_EQ(g.state.boss.hp, hp);
}

TEST(a_strong_boss_pays_more) {
  Game g = fresh(at(0, 8));
  g.state.boss.tier = balance::kBossLegendaryTier;
  int stars = g.state.wallet.stars;
  g.take_events();
  for (int h = 10; h < 20; h++) move(g, 0, h, 59);
  CHECK_EQ(g.state.boss.hp, 0);
  int extra = (balance::kBossLegendaryTier - 1) * balance::kBossStarsPerTier;
  CHECK(g.state.wallet.stars >= stars + balance::kRewardBoss.stars + extra);
  const std::vector<Event> events = g.take_events();
  const Event* loot = find_event(events, EventType::BossLoot);
  CHECK(loot != nullptr);
  if (loot) CHECK(kCatalog[loot->value].rarity == Rarity::Legendary);
  // An undo of last week's habit changes nothing on the next boss.
  g.tick(at(3, 8));
  int next_hp = g.state.boss.hp, damage = g.state.boss.damage;
  g.undo_drink(at(3, 9));
  CHECK_EQ(g.state.boss.hp, next_hp);
  CHECK_EQ(g.state.boss.damage, damage);
}

TEST(the_hard_quest_pays_a_star) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 9));
  int clear_four = quest_kind_named("Clear a list of 4 or more tasks");
  CHECK_EQ(quest_tier(clear_four), 2);
  g.state.days[d].quest_swap[2] = clear_four;
  int stars = g.state.wallet.stars;
  std::vector<int> ids;
  for (int i = 0; i < 4; i++) ids.push_back(g.add_task("Task", d, -1));
  for (int id : ids) g.complete_task(id, at(0, 10));
  CHECK(g.quests(at(0, 10))[2].done);
  CHECK_EQ(g.state.wallet.stars, stars + balance::kRewardHardQuest.stars);
  CHECK_EQ(g.day(d).earned.times[(int)Source::HardQuest], 1);
  g.undo_task(ids[3], at(0, 11));
  CHECK(!g.quests(at(0, 11))[2].done);
  CHECK_EQ(g.state.wallet.stars, stars);
}

TEST(clear_the_list_pays_once) {
  Game g = fresh(at(0, 8));
  int d = day_of(at(0, 9));
  int a = g.add_task("A", d, -1), b = g.add_task("B", d, -1);
  g.complete_task(a, at(0, 10));
  CHECK_EQ(g.day(d).earned.times[(int)Source::ClearList], 0); // one still open
  int coins = g.state.wallet.coins;
  g.take_events();
  g.complete_task(b, at(0, 10));
  CHECK(has_event(g.take_events(), EventType::ListCleared));
  CHECK_EQ(g.day(d).earned.times[(int)Source::ClearList], 1);
  int paid = g.state.wallet.coins - coins;
  g.undo_task(b, at(0, 11));
  CHECK_EQ(g.day(d).earned.times[(int)Source::ClearList], 0);
  CHECK_EQ(g.state.wallet.coins, coins);
  g.complete_task(b, at(0, 12));
  CHECK_EQ(g.state.wallet.coins - coins, paid); // undo and redo: the same, never more
  int c = g.add_task("C", d, -1);
  g.complete_task(c, at(0, 13));
  CHECK_EQ(g.day(d).earned.times[(int)Source::ClearList], 1); // once a day
}

TEST(the_weekly_challenge) {
  Game g = fresh(at(3, 8)); // a Monday
  int week = week_of_day(day_of(at(3, 9)));
  WeeklyChallenge c = g.challenge(at(3, 9));
  CHECK(!c.text.empty());
  CHECK(c.goal > 0);
  CHECK(!c.done);
  // Make it "Finish 15 tasks" and do them over two days.
  int tasks_kind = -1;
  for (int kind = 0; kind < 16; kind++)
    if (format_challenge(kind) == "Finish " + std::to_string(balance::kChallengeTasks) + " tasks") tasks_kind = kind;
  CHECK(tasks_kind >= 0);
  g.state.challenge = Challenge{week, tasks_kind, false, -1};
  int stars = g.state.wallet.stars;
  std::vector<int> ids;
  for (int i = 0; i < balance::kChallengeTasks; i++) ids.push_back(g.add_task("T", -1, -1));
  for (int i = 0; i < 8; i++) g.complete_task(ids[i], at(3, 10));
  CHECK_EQ(g.challenge(at(3, 11)).progress, 8);
  g.take_events();
  for (int i = 8; i < balance::kChallengeTasks; i++) g.complete_task(ids[i], at(4, 10));
  CHECK(has_event(g.take_events(), EventType::ChallengeDone));
  CHECK(g.challenge(at(4, 11)).done);
  CHECK_EQ(g.state.wallet.stars, stars + balance::kRewardChallenge.stars);
  // An undo that makes it no longer hold takes it back; doing it again pays again.
  g.undo_task(ids.back(), at(4, 12));
  CHECK(!g.challenge(at(4, 12)).done);
  CHECK_EQ(g.state.wallet.stars, stars);
  g.complete_task(ids.back(), at(4, 13));
  CHECK_EQ(g.state.wallet.stars, stars + balance::kRewardChallenge.stars);
  // Next week is another.
  CHECK(!g.challenge(at(10, 9)).done);
}

TEST(the_weekly_challenge_can_be_swapped_once) {
  Game g = fresh(at(3, 8));
  g.state.wallet.coins = 200;
  CHECK_EQ(g.challenge_reroll_price(at(3, 9)), 0); // from level 5
  g.state.wallet.xp_total = xp_to_reach(balance::kRerollLevel);
  int before = g.challenge(at(3, 9)).kind;
  CHECK(g.reroll_challenge(at(3, 9)));
  CHECK(g.challenge(at(3, 9)).kind != before);
  CHECK_EQ(g.state.wallet.coins, 200 - balance::kChallengeRerollPrice);
  CHECK_EQ(g.challenge_reroll_price(at(3, 9)), 0); // once a week
  g.undo_reroll_challenge(at(3, 9));
  CHECK_EQ(g.challenge(at(3, 9)).kind, before);
  CHECK_EQ(g.state.wallet.coins, 200);
}

TEST(on_time_pays_a_bonus) {
  Game g = fresh(at(0, 7));
  int d = day_of(at(0, 9));
  int dose = g.state.vitamins[0].minute;
  int xp = g.state.wallet.xp_total;
  g.take_vitamin(0, day_start(d) + (dose - balance::kDayStartHour * 60 + 10) * kMinute); // 10 minutes late
  int bonus = balance::kRewardVitamin.xp * balance::kOnTimeXpPercent / 100;
  CHECK(bonus > 0);
  CHECK_EQ(g.day(d).earned.times[(int)Source::OnTime], 1);
  int with_bonus = g.state.wallet.xp_total - xp;
  g.undo_vitamin(0, at(0, 12));
  CHECK_EQ(g.state.wallet.xp_total, xp);
  CHECK_EQ(g.day(d).earned.times[(int)Source::OnTime], 0);
  g.take_vitamin(0, at(0, 20)); // late: no bonus
  CHECK_EQ(g.state.wallet.xp_total - xp, with_bonus - bonus);
  // A task done by its time.
  int task = g.add_task("Call", d, 15 * 60);
  xp = g.state.wallet.xp_total;
  g.complete_task(task, at(0, 14));
  CHECK_EQ(g.day(d).earned.times[(int)Source::OnTime], 1);
  g.undo_task(task, at(0, 14));
  CHECK_EQ(g.state.wallet.xp_total, xp);
  CHECK_EQ(g.day(d).earned.times[(int)Source::OnTime], 0);
  g.complete_task(task, at(0, 16)); // after its time
  CHECK_EQ(g.day(d).earned.times[(int)Source::OnTime], 0);
  // A weigh-in within the hour of its reminder.
  g.log_weight(80, day_start(d) + (g.state.weigh_in_minute - balance::kDayStartHour * 60) * kMinute);
  CHECK_EQ(g.day(d).earned.times[(int)Source::OnTime], 1);
}

TEST(the_streak_chest_and_milestones) {
  Game g = fresh(at(0, 8));
  int stars = 0, coins = 0, milestones = 0;
  int treat = -1;
  for (int d = 0; d < 7; d++) {
    perfect_day(g, d);
    if (d == 6) CHECK_EQ(g.streak_chest_tonight(at(d, 21)), balance::kChestCoins[6]);
    g.take_events();
    g.tick(at(d + 1, 5));
    for (const Event& e : g.take_events()) {
      if (e.type == EventType::StreakChest) {
        coins += e.value;
        if (!e.text.empty()) treat = find_catalog_entry("treat_catnip");
      }
      if (e.type == EventType::StreakMilestone) milestones++, stars += std::stoi(e.text);
    }
  }
  CHECK_EQ(g.state.streaks.overall, 7);
  int week = 0;
  for (int c : balance::kChestCoins) week += c;
  CHECK_EQ(coins, week);
  CHECK_EQ(milestones, 1);
  CHECK_EQ(stars, balance::kStreakMilestoneStars[0]);
  CHECK(treat >= 0);
  int treats = 0;
  for (int i = 0; i < kCatalogCount; i++)
    if (kCatalog[i].kind == Kind::Treat) treats += g.owned_count(i);
  CHECK_EQ(treats, 1);
  CHECK_EQ(g.day(day_of(at(6, 12))).earned.times[(int)Source::StreakMilestone], 1);
  // A day that doesn't count: no chest.
  g.take_events();
  g.tick(at(8, 5));
  CHECK(!has_event(g.take_events(), EventType::StreakChest));
}

TEST(phase_5_saves_and_loads) {
  Game g = fresh(at(3, 8));
  int d = day_of(at(3, 9));
  g.state.boss.tier = 3;
  g.state.boss.damage = 1234;
  g.state.boss.past_damage[0] = 900, g.state.boss.past_damage[1] = 800;
  g.state.wallet.xp_total = xp_to_reach(balance::kRerollLevel);
  g.state.wallet.coins = 100;
  g.reroll_challenge(at(3, 9));
  g.take_vitamin(0, day_start(d) + (g.state.vitamins[0].minute - balance::kDayStartHour * 60) * kMinute);
  int task = g.add_task("Call", d, 15 * 60);
  g.complete_task(task, at(3, 14));
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK_EQ(h.state.boss.tier, 3);
  CHECK_EQ(h.state.boss.past_damage[1], 800);
  CHECK_EQ(h.challenge(at(3, 10)).kind, g.challenge(at(3, 10)).kind);
  // The undos still pay back exactly what was paid.
  int xp = h.state.wallet.xp_total;
  h.undo_task(task, at(3, 15));
  h.undo_vitamin(0, at(3, 15));
  int bonus = (balance::kRewardTask.xp + balance::kRewardVitamin.xp) * balance::kOnTimeXpPercent / 100;
  CHECK(xp - h.state.wallet.xp_total >= bonus + balance::kRewardTask.xp + balance::kRewardVitamin.xp - 1);
  CHECK_EQ(h.day(d).earned.times[(int)Source::OnTime], 0);

  // A save from before: tier 1 and no past weeks.
  std::string old;
  std::istringstream lines(text);
  for (std::string line; std::getline(lines, line);) {
    if (line.rfind("boss ", 0) == 0) {
      std::istringstream in(line);
      std::string key;
      int week, hp, max, defeated;
      in >> key >> week >> hp >> max >> defeated;
      line = "boss " + std::to_string(week) + " " + std::to_string(hp) + " " + std::to_string(max) + " " +
             std::to_string(defeated);
    }
    if (line.rfind("challenge ", 0) != 0 && line.rfind("task_on_time ", 0) != 0) old += line + "\n";
  }
  Game k;
  CHECK(k.deserialize(old));
  CHECK_EQ(k.state.boss.tier, 1);
  CHECK_EQ(k.state.boss.past_damage[0], -1);
}

// ------------------------------------------------------------------ phase 6: trophies

TEST(trophies_are_whole_and_saved_by_key) {
  CHECK_EQ(kTrophyCount, 80);
  int per_tier[4] = {};
  for (int i = 0; i < kTrophyCount; i++) {
    TrophyInfo t = trophy_info(i);
    CHECK(t.need > 0);
    CHECK(t.shelf >= 0 && t.shelf < kTrophyShelves);
    CHECK_EQ(find_trophy(t.key), i);
    per_tier[(int)t.tier]++;
    for (int j = 0; j < i; j++) CHECK(std::string(trophy_info(j).key) != t.key);
  }
  CHECK_EQ(per_tier[(int)TrophyTier::Platinum], 2);
}

TEST(a_trophy_pays_once_and_an_undo_takes_it_back) {
  Game g = fresh_with_trophies(at(0, 8));
  int first_sip = find_trophy("first_sip");
  int stars = g.state.wallet.stars;
  g.take_events();
  g.drink(at(0, 9));
  CHECK(g.trophy_won(first_sip));
  CHECK(has_event(g.take_events(), EventType::TrophyWon));
  CHECK_EQ(g.state.wallet.stars, stars + balance::kTrophyRewards[0].stars);
  g.undo_drink(at(0, 9));
  CHECK(!g.trophy_won(first_sip));
  CHECK_EQ(g.state.wallet.stars, stars);
  g.drink(at(0, 9));
  g.drink(at(0, 9));
  CHECK_EQ(g.state.wallet.stars, stars + balance::kTrophyRewards[0].stars); // once
  CHECK_EQ(g.trophy_progress(find_trophy("twenty_five_litres"), at(0, 10)), 2);
}

TEST(forgotten_days_go_to_the_day_archive_as_the_save_wrote_them) {
  Game g = fresh(at(0, 8));
  g.drink(at(0, 9));
  int d0 = day_of(at(0, 9));
  CHECK(g.take_archived_days().empty()); // nothing forgotten yet
  g.tick(at(balance::kKeepDays - 1, 9));
  CHECK(g.take_archived_days().empty()); // day 0 is still kept
  std::string before = g.serialize();    // with day 0 as it is now: closed
  size_t at_line = before.find("\nday " + std::to_string(d0) + " ");
  CHECK(at_line != std::string::npos);
  std::string day_line = before.substr(at_line + 1, before.find('\n', at_line + 1) - at_line);
  g.tick(at(balance::kKeepDays + 1, 9));
  std::string archived = g.take_archived_days();
  CHECK(archived.find(day_line) == 0); // its line, first: the oldest day
  CHECK(archived.find("earned " + std::to_string(d0) + " glass 1 ") != std::string::npos);
  CHECK(g.serialize().find("\nday " + std::to_string(d0) + " ") == std::string::npos);
  CHECK(g.take_archived_days().empty()); // taken once
}

// The board puts the days in PSRAM through pet::day_memory; blocks made before it was set are freed all the same.
static int s_day_blocks = 0;
TEST(the_days_use_the_platform_s_memory_when_it_gives_one) {
  Game before = fresh(at(0, 8));
  before.drink(at(0, 9)); // made with the usual heap
  day_memory = [](size_t bytes) {
    s_day_blocks++;
    return std::malloc(bytes);
  };
  Game g = fresh(at(0, 8));
  g.drink(at(0, 9));
  g.drink(at(1, 9));
  CHECK(s_day_blocks >= 2); // a day each, and their glasses
  before.drink(at(1, 9));   // a game from before: mixed blocks, freed with std::free
  day_memory = nullptr;
  int blocks = s_day_blocks;
  Game h = fresh(at(0, 8));
  h.drink(at(0, 9));
  CHECK_EQ(s_day_blocks, blocks);
}

TEST(lifetime_counts_outlive_the_kept_days) {
  Game g = fresh_with_trophies(at(0, 8));
  g.drink(at(0, 9));
  g.drink(at(0, 9));
  int glasses = g.totals().glasses;
  CHECK_EQ(glasses, 2);
  g.tick(at(balance::kKeepDays + 5, 9)); // day 0 is forgotten
  CHECK(g.day(day_of(at(0, 9))).glasses() == 0);
  CHECK_EQ(g.totals().glasses, glasses);
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK_EQ(h.totals().glasses, glasses);
  CHECK(h.trophy_won(find_trophy("first_sip")));
}

TEST(streak_trophies_come_when_a_day_ends) {
  Game g = fresh_with_trophies(at(0, 8));
  int water_week = find_trophy("water_week");
  for (int d = 0; d < 7; d++) perfect_day(g, d);
  CHECK(!g.trophy_won(water_week)); // 6 days closed so far
  g.tick(at(7, 5));
  CHECK(g.trophy_won(water_week));
  CHECK(g.trophy_won(find_trophy("perfect_week")));
  CHECK(g.trophy_won(find_trophy("perfect_day")));
  CHECK(!g.trophy_won(find_trophy("completionist")));
  // An undo the next day doesn't take back what a day's end gave.
  g.drink(at(7, 9));
  g.undo_drink(at(7, 9));
  CHECK(g.trophy_won(water_week));
}

TEST(a_trophy_gate) {
  Game g = fresh_with_trophies(at(0, 8));
  Requirement need{.trophies = 3};
  CHECK(g.check(need).gate == Gate::Trophies);
  for (int i = 0; i < 3; i++) g.state.trophy_day[i] = 0;
  CHECK(g.check(need).met());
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

TEST(speech_request) {
  // A second at the speaker's rate becomes a second at the speech rate, however it is cut into pieces.
  std::vector<int16_t> in(22050), whole(20000), pieces(20000);
  for (size_t i = 0; i < in.size(); i++) in[i] = (int16_t)(8000 * std::sin(i * 2 * 3.14159265 * 440 / 22050));
  hal::Downsampler once(22050, hal::kSpeechRate), bit_by_bit(22050, hal::kSpeechRate);
  size_t count = once.run(in.data(), in.size(), whole.data(), whole.size());
  CHECK(count >= 15999 && count <= 16001);
  size_t done = 0;
  for (size_t at = 0; at < in.size(); at += 256)
    done += bit_by_bit.run(&in[at], std::min<size_t>(256, in.size() - at), &pieces[done], pieces.size() - done);
  CHECK_EQ(done, count);
  CHECK(whole == pieces);
  bool same_tone = true;
  for (size_t i = 1; i < count; i++) // one input sample late
    same_tone =
        same_tone && std::abs(whole[i] - 8000 * std::sin((i / 16000.0 - 1 / 22050.0) * 2 * 3.14159265 * 440)) < 80;
  CHECK(same_tone);
  hal::Downsampler full(22050, hal::kSpeechRate);
  CHECK_EQ(full.run(in.data(), in.size(), pieces.data(), 100), (size_t)100); // never past the room given

  std::string header = hal::wav_header(16000);
  CHECK_EQ(header.size(), (size_t)44);
  CHECK(header.substr(40) == std::string("\x00\x7D\x00\x00", 4)); // 32000 bytes
}

TEST(speech_answer) {
  std::string text;
  CHECK(hal::speech_text("{\"text\":\" Call Mum tomorrow at 5. \"}", text));
  CHECK(text == std::string("Call Mum tomorrow at 5."));
  ParsedTask task = parse_task(text);
  CHECK(task.title == std::string("Call Mum"));
  CHECK_EQ(task.day_offset, 1);
  CHECK_EQ(task.minute, 17 * 60);
  CHECK(hal::speech_text("{\"text\": \"Say \\\"hi\\\"\\nto Tom\\u2019s cat\"}", text));
  CHECK(text == std::string("Say \"hi\" to Tom's cat"));
  CHECK(hal::speech_text("{\"text\":\"\"}", text) && text.empty());
  CHECK(!hal::speech_text("{\"detail\":\"Not authenticated\"}", text));
  CHECK(!hal::speech_text("{\"text\":\"cut sho", text));
  CHECK(!hal::speech_text("", text));
}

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

TEST(tutorial_and_hints_show_once) {
  Game g = fresh();
  CHECK(!g.state.guide.tutorial_done);
  CHECK(!g.hint_waiting(Hint::Tasks)); // the tutorial comes first
  g.finish_tutorial();
  CHECK(g.hint_waiting(Hint::Tasks));
  g.see_hint(Hint::Tasks);
  CHECK(!g.hint_waiting(Hint::Tasks));
  CHECK(g.hint_waiting(Hint::Shop));

  // Both are remembered in the save.
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.state.guide.tutorial_done);
  CHECK(!h.hint_waiting(Hint::Tasks));
  CHECK(h.hint_waiting(Hint::Shop));

  // A save from before the tutorial: its player needs neither.
  size_t line = text.find("guide ");
  text.erase(line, text.find('\n', line) + 1 - line);
  CHECK(h.deserialize(text));
  CHECK(h.state.guide.tutorial_done);
  CHECK(!h.hint_waiting(Hint::Shop));

  h.restart_tutorial();
  CHECK(!h.state.guide.tutorial_done);
  h.finish_tutorial();
  CHECK(h.hint_waiting(Hint::Tasks));
}
