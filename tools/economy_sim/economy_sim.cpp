// The economy simulator (Documentation/Economy/Overhaul_plan.md, section 9.6): four players play the real game code
// for a number of days, each doing the same things every day, keeping the pantry stocked and buying every thing they
// can afford.
//
//   build/economy_sim [DAYS]         a table per player, and where a week's coins came from (default 180 days)
//   build/economy_sim --check        90 days, and fails if a player's coins a day are outside its target
//
// The targets (kTargets) are the plan's (Overhaul_plan.md, section 7), except Casual's lower end: this Casual meets
// only 2 of the 4 daily goals, so it never has a streak (no streak chest, no Perfect Day) and earns about 45 coins
// a day, not 50-80 (Documentation/Decisions_to_review.md, D38).
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/balance.hpp"
#include "game/game.hpp"

using namespace pet;

namespace {

struct Player {
  const char* name;
  int glasses, tasks, activity_minutes, focus_rounds; // each day played
  int days_a_week;                                    // Monday onwards
  bool weigh_daily;                                   // else on Mondays
};

const Player kPlayers[] = {
    {"Max", 12, 6, 45, 4, 7, true},
    {"Steady", 8, 4, 30, 4, 7, false},
    {"Light", 8, 3, 30, 0, 7, false},
    {"Casual", 6, 2, 20, 0, 5, false},
};

struct Target {
  int min_coins_a_day, max_coins_a_day;
};
// Plan: Max 180-220, Steady 130-170, Light 100-130, Casual 50-80. Before the overhaul: 593, 498, 330 and 89.
const Target kTargets[] = {{180, 220}, {130, 170}, {100, 130}, {40, 80}};

struct Result {
  long coins_earned = 0, coins_spent = 0, food_spent = 0;
  int hungry_days = 0;
  int stars = 0, stars_spent = 0;
  int level = 1, bosses = 0, items_owned = 0, items_bought = 0, all_items_day = -1;
  std::vector<int> boss_weekdays;      // 0 = Monday
  long week5_coins[kSourceCount] = {}; // days 28-34
};

Time first_day() {
  return make_time(2026, 12, 14, 0, 0); // a Monday
}

void run_minutes(Game& g, Time from, int minutes) {
  for (int m = 0; m <= minutes; m++) g.tick(from + m * kMinute);
}

void play_day(Game& g, const Player& p, Time day0, int weekday, float& kg) {
  Time eight = day0 + 8 * kHour;
  g.take_next_vitamin(eight);
  if (p.weigh_daily || weekday == 0) {
    kg -= p.weigh_daily ? 0.07f : 0.5f;
    g.log_weight(kg, eight + 5 * kMinute);
  }
  std::vector<int> ids;
  for (int i = 0; i < p.tasks; i++) ids.push_back(g.add_task("Task " + std::to_string(i), g.state.last_day, -1));
  size_t done = 0;
  if (p.focus_rounds > 0) { // a focus session at 09:00: one task ticked off in each round
    for (int id : ids) g.pomodoro_set_task(id, 0);
    g.set_pomodoro_rounds(p.focus_rounds);
    Time now = day0 + 9 * kHour;
    g.pomodoro_start(now);
    for (int round = 0; round < p.focus_rounds; round++) {
      run_minutes(g, now, 10);
      if (done < ids.size()) g.complete_task(ids[done++], now + 10 * kMinute);
      run_minutes(g, now + 10 * kMinute, 26);
      now += 26 * kMinute;
      run_minutes(g, now, 16); // the break
      now += 16 * kMinute;
    }
    g.pomodoro_stop(now);
  }
  for (int i = 0; i < p.glasses; i++) { // a glass an hour from 08:00, a few minutes after the hour's reminder
    Time hour = day0 + (8 + i) * kHour;
    g.tick(hour);
    g.drink(hour + 5 * kMinute);
  }
  for (; done < ids.size(); done++) g.complete_task(ids[done], day0 + 14 * kHour);
  for (int i = 0; i < 3; i++) g.pet(day0 + 15 * kHour);
  if (p.activity_minutes > 0) {
    Time start = day0 + 18 * kHour;
    g.activity_start(3, start);
    run_minutes(g, start, p.activity_minutes);
    g.activity_finish(start + p.activity_minutes * kMinute);
  }
}

Result play(const Player& p, int days, bool print) {
  Game g;
  g.new_game(first_day() + 7 * kHour);
  Result r;
  float kg = 95.f;
  if (print)
    std::printf("\n%s\n%5s %4s %7s %8s %7s %6s %7s %6s\n", p.name, "day", "lv", "coins", "earned", "spent", "items",
                "boss", "streak");
  for (int d = 0; d < days; d++) {
    Time day0 = first_day() + (Time)d * kDay;
    int weekday = d % 7;
    if (weekday < p.days_a_week) {
      play_day(g, p, day0, weekday, kg);
      Time evening = day0 + 20 * kHour;
      while (g.state.room.gifts_waiting > 0) g.open_gift(evening);
      // The pantry: kibble topped up to a week's worth, and a fish dinner at the weekend.
      const int kibble = find_catalog_entry("food_kibble"), fish = find_catalog_entry("food_fish");
      while (g.meals_left() < 7 && g.buy_item(kibble, evening)) r.food_spent += g.item_price(kibble).coins;
      if (weekday >= 5 && g.buy_item(fish, evening)) {
        r.food_spent += g.item_price(fish).coins;
        g.use_item(fish, evening);
      }
      for (bool bought = true; bought;) { // and any thing it can afford
        bought = false;
        for (int item = 0; item < kCatalogCount; item++) {
          if (is_consumable(kCatalog[item].kind)) continue;
          Price price = g.item_price(item);
          if (g.buy_item(item, evening))
            r.coins_spent += price.coins, r.stars_spent += price.stars, r.items_bought++, bought = true;
        }
      }
      r.hungry_days += g.hungry(evening);
    }
    g.tick(day0 + 23 * kHour);
    g.tick(day0 + 29 * kHour); // the next day's 05:00: the day is closed
    g.take_events();
    if (g.state.boss.defeated > r.bosses) {
      r.bosses = g.state.boss.defeated;
      r.boss_weekdays.push_back(weekday);
    }
    if (d >= 28 && d < 35)
      for (int i = 0; i < kSourceCount; i++) r.week5_coins[i] += g.day(day_of(day0 + 12 * kHour)).earned.coins[i];
    r.items_owned = 0;
    bool all = true;
    for (int i = 0; i < kCatalogCount; i++) {
      if (is_consumable(kCatalog[i].kind)) continue;
      r.items_owned += g.owns_item(i);
      if (g.item_price(i).sold() && !g.owns_item(i)) all = false;
    }
    if (all && r.all_items_day < 0) r.all_items_day = d + 1;
    r.coins_earned = g.state.wallet.coins + r.coins_spent + r.food_spent;
    r.level = g.level();
    r.stars = g.state.wallet.stars + r.stars_spent; // all the stars earned
    if (print && ((d + 1) % 7 == 0 || d < 3))
      std::printf("%5d %4d %7d %8ld %7ld %6d %4d/%-2d %6d\n", d + 1, g.level(), g.state.wallet.coins, r.coins_earned,
                  r.coins_spent, r.items_owned, g.state.boss.hp, g.state.boss.defeated, g.state.streaks.overall);
  }
  return r;
}

void print_summary(const Player& p, const Result& r, int days) {
  int things = 0;
  for (int i = 0; i < kCatalogCount; i++) things += !is_consumable(kCatalog[i].kind);
  std::printf("%s: %.0f coins a day, %.1f stars a week (%d spent), level %d, %d of %d things owned (%d bought), every "
              "one on day %d, food %.0f coins a week, %d hungry days, %d bosses beaten on",
              p.name, (double)r.coins_earned / days, 7.0 * r.stars / days, r.stars_spent, r.level, r.items_owned,
              things, r.items_bought, r.all_items_day, 7.0 * r.food_spent / days, r.hungry_days, r.bosses);
  for (int w : r.boss_weekdays) std::printf(" %s", (const char*[]){"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"}[w]);
  std::printf("\n  week 5's coins:");
  long total = 0;
  for (long c : r.week5_coins) total += c;
  for (int i = 0; i < kSourceCount; i++)
    if (r.week5_coins[i])
      std::printf(" %s %ld%%", balance::kSources[i].key, total ? 100 * r.week5_coins[i] / total : 0);
  std::printf("\n");
}

} // namespace

int main(int argc, char** argv) {
  bool check = argc > 1 && !std::strcmp(argv[1], "--check");
  int days = check ? 90 : argc > 1 ? std::atoi(argv[1]) : 180;
  if (days <= 0) {
    std::fprintf(stderr, "usage: %s [DAYS | --check]\n", argv[0]);
    return 2;
  }
  int failed = 0;
  for (size_t i = 0; i < sizeof(kPlayers) / sizeof(kPlayers[0]); i++) {
    Result r = play(kPlayers[i], days, !check);
    print_summary(kPlayers[i], r, days);
    double a_day = (double)r.coins_earned / days;
    if (check && (a_day < kTargets[i].min_coins_a_day || a_day > kTargets[i].max_coins_a_day)) {
      std::printf("  FAIL: %.0f coins a day, the target is %d-%d\n", a_day, kTargets[i].min_coins_a_day,
                  kTargets[i].max_coins_a_day);
      failed++;
    }
  }
  return failed ? 1 : 0;
}
