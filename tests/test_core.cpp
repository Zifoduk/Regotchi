// Unit tests for the game rules. Run: ctest --test-dir build  (or ./build/core_tests)
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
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
  CHECK_EQ(empty.goals_met, 1); // no tasks counts as met
  CHECK(empty.tasks && !empty.water && !empty.streak_day);
  CHECK_EQ(empty.quests, 3);

  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(0, 10 + i % 8));
  g.take_vitamin(0, at(0, 9, 30));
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
  // Adopted on Monday: four perfect days, then three days with nothing done (no tasks still counts as met).
  Game g = fresh(at(3, 8));
  for (int d = 3; d < 7; d++) perfect_day(g, d);
  g.tick(at(9, 20));
  WeekReport report = g.week_report(day_of(at(9, 20)));
  CHECK_EQ(report.days, 7);
  CHECK_EQ(report.goals_possible, 28);
  CHECK_EQ(report.goals_met, 4 * 4 + 3);
  CHECK_EQ(report.perfect_days, 4);
  CHECK_EQ(report.grade, 'C'); // 19 of 28 is 67 %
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
    CHECK(kRoomItems[loot->value].rarity != Rarity::Common);
    CHECK_EQ(g.placed_item(kRoomItems[loot->value].spot), loot->value); // its spot was empty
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

  g.state.coins = 1000;
  CHECK(g.buy_item(rug, at(0, 9)));
  CHECK_EQ(g.state.coins, 1000 - balance::kItemPrices[rug].coins);
  CHECK(g.owns_item(rug));
  CHECK_EQ(g.placed_item(RoomSpot::Rug), rug); // an empty spot is filled straight away
  CHECK(!g.buy_item(rug, at(0, 9)));           // only one of each

  g.undo_buy(rug, at(0, 9));
  CHECK_EQ(g.state.coins, 1000);
  CHECK(!g.owns_item(rug));
  CHECK_EQ(g.placed_item(RoomSpot::Rug), -1);

  CHECK(!g.buy_item(plant, at(0, 9))); // still locked
  g.state.level = 6;
  CHECK(g.buy_item(rug, at(0, 9)));
  CHECK(g.buy_item(star_rug, at(0, 9)));
  CHECK_EQ(g.placed_item(RoomSpot::Rug), rug); // a full spot keeps what it has
  g.place_item(star_rug);
  CHECK_EQ(g.placed_item(RoomSpot::Rug), star_rug);
  g.place_item(star_rug); // again: take it out
  CHECK_EQ(g.placed_item(RoomSpot::Rug), -1);
  g.place_item(plant); // not owned
  CHECK_EQ(g.placed_item(RoomSpot::Floor), -1);

  g.state.level = 99;
  CHECK(!g.item_unlocked(golden_fish)); // legendary items are never sold
  CHECK(!g.buy_item(golden_fish, at(0, 9)));
  CHECK(!g.buy_item(-1, at(0, 9)));
  CHECK(!g.buy_item(kRoomItemCount, at(0, 9)));
  CHECK_EQ(g.next_unlock(), -1);
}

TEST(level_up_unlocks_shop_items) {
  Game g = fresh(at(0, 8));
  g.state.xp = g.xp_for_next_level() - 1;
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
  perfect_day(g, 0); // a Perfect Day always brings a present
  CHECK_EQ(g.day(day_of(at(0, 9))).gifts_found, 1);
  CHECK_EQ(g.state.room.gifts_waiting, 1);
  for (int i = 0; i < 6; i++) g.pet(at(0, 21)); // more quests may be done, but one gift a day is the limit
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

  // Once every item is owned, a present holds coins.
  g.state.room.owned = (1u << kRoomItemCount) - 1;
  g.state.room.gifts_waiting = 1;
  int coins = g.state.coins;
  g.open_gift(at(0, 21));
  CHECK_EQ(g.state.coins, coins + balance::kGiftCoins);
  const std::vector<Event> second = g.take_events();
  opened = find_event(second, EventType::GiftOpened);
  CHECK(opened != nullptr);
  if (opened) CHECK_EQ(opened->value, -1);
}

TEST(room_saves_and_loads) {
  Game g = fresh(at(0, 8));
  g.state.coins = 500;
  g.buy_item(0, at(0, 9));
  g.state.room.gifts_waiting = 2;
  std::string text = g.serialize();
  Game h;
  CHECK(h.deserialize(text));
  CHECK(h.serialize() == text);
  CHECK(h.owns_item(0));
  CHECK_EQ(h.placed_item(RoomSpot::Rug), 0);
  CHECK_EQ(h.state.room.gifts_waiting, 2);

  // A spot holding an item that is not owned, doesn't exist or belongs elsewhere is emptied on loading.
  std::string broken = text;
  broken.replace(broken.find("room 1 -1 -1 -1 0"), 17, "room 1 0 77 -1 -1");
  CHECK(h.deserialize(broken));
  for (int spot = 0; spot < kRoomSpots; spot++) CHECK_EQ(h.state.room.placed[spot], -1);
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

TEST(bonus_glasses_past_the_goal) {
  Game g = fresh();
  for (int i = 0; i < g.state.water_goal; i++) g.drink(at(0, 10));
  int xp = g.state.xp, coins = g.state.coins;
  CHECK(g.is_bonus_glass(g.state.water_goal + 1));
  g.drink(at(0, 11));
  CHECK_EQ(g.state.xp - xp, balance::kRewardBonusGlass.xp);
  CHECK_EQ(g.state.coins - coins, balance::kRewardBonusGlass.coins);
  g.undo_drink(at(0, 11));
  CHECK_EQ(g.state.xp, xp);
  CHECK_EQ(g.state.coins, coins);
  for (int i = 0; i < balance::kWaterRewardExtra; i++) g.drink(at(0, 12));
  xp = g.state.xp;
  g.drink(at(0, 13)); // past the bonus glasses: no reward
  CHECK(!g.is_bonus_glass(g.state.water_goal + balance::kWaterRewardExtra + 1));
  CHECK_EQ(g.state.xp, xp);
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
    if (line.rfind("day", 0) == 0) line = line.substr(0, line.rfind(' ', line.rfind(' ') - 1));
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
    CHECK_EQ(g.state.weights.size(), 9u);
    CHECK_EQ(g.state.tasks.size(), 2u);
    CHECK(g.state.tasks[0].title == "Call mum");
    CHECK_EQ(g.state.days.size(), 10u);
    CHECK_EQ(g.state.level, 6);
    CHECK(g.state.alarm.enabled);
    Game h;
    CHECK(h.deserialize(g.serialize()));
    CHECK(h.serialize() == g.serialize());
    if (text.str().rfind(current_version + "\n", 0) == 0) has_current = true;
  }
  CHECK(count >= 2);
  CHECK(has_current); // raising kSaveVersion needs a save of the new version in tests/saves/

  // The optional values that early version 1 saves lack get their defaults.
  std::ifstream file(std::string(SAVES_DIR) + "/v1_early.txt");
  std::stringstream text;
  text << file.rdbuf();
  Game g;
  CHECK(g.deserialize(text.str()));
  CHECK_EQ(g.state.weigh_in_minute, fresh().state.weigh_in_minute);
  CHECK_EQ(g.state.settings.volume[kSoundReminder], fresh().state.settings.volume[kSoundReminder]);
  CHECK(g.state.plan.pace > 0);
  CHECK_EQ(g.state.plan.start_day, g.state.weights.front().day);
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
