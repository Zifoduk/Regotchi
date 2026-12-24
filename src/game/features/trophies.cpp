// Trophies (Documentation/Idea.md, "Trophy cabinet"; Overhaul_plan.md, section 6.7): 80 of them, for real
// achievements in every habit, on 8 shelves. Each is won once and stays won, and pays by its tier
// (balance::kTrophyRewards: stars and XP, no coins).
//
//  - Lifetime counts come from Game::totals(): the days still kept, plus what the forgotten ones added up to
//    (State::lifetime). So an undo changes a count exactly, and recheck_trophies() takes back a trophy won that day
//    that no longer holds (with its reward), like a quest.
//  - Streak trophies are worked out from the streaks, which change only when a day ends: nothing can undo them.
//  - Checked after every action (check_goals), once a minute (for focus rounds and expeditions, which end by
//    themselves) and when a day ends.
#include <algorithm>
#include <set>

#include "game/game.hpp"

namespace pet {

namespace {

using Have = int (*)(const Game& g, const Totals& t, int d);

struct TrophyRule {
  const char* key; // its name in the save: never change one
  const char* name;
  const char* how;
  TrophyTier tier;
  int shelf;
  int need; // won when have() reaches it
  Have have;
};

constexpr TrophyTier B = TrophyTier::Bronze, S = TrophyTier::Silver, G = TrophyTier::Gold, P = TrophyTier::Platinum;

int times(const Totals& t, Source source) {
  return t.times[(int)source];
}

int today_times(const Game& g, int d, Source source) {
  return g.day(d).earned.times[(int)source];
}

// Days in a row, up to d, for which holds() is true (today counts once it holds; until then the run up to yesterday).
int days_in_a_row(const Game& g, int d, bool (*holds)(const Game&, int)) {
  int from = holds(g, d) ? d : d - 1;
  int n = 0;
  for (int each = from; each > from - balance::kKeepDays && holds(g, each); each--) n++;
  return n;
}

// Weeks in a row with a weigh-in, up to this week (or last week, if there has been none yet this week).
int weeks_weighed_in_a_row(const Game& g, int d) {
  std::set<int> weeks;
  for (const WeightEntry& entry : g.state.weights) weeks.insert(week_of_day(entry.day));
  int week = week_of_day(d);
  if (!weeks.count(week)) week--;
  int n = 0;
  while (weeks.count(week - n)) n++;
  return n;
}

// Weeks since the weight goal was reached with every weigh-in since within 1 kg of it.
int weeks_holding_goal(const Game& g, int d) {
  const State& s = g.state;
  if (s.goal_kg <= 0) return 0;
  int since = -1;
  for (const WeightEntry& entry : s.weights) {
    if (since < 0 && entry.kg <= s.goal_kg)
      since = entry.day;
    else if (since >= 0 && entry.kg > s.goal_kg + 1.0f)
      since = entry.day; // slipped: count again from here
  }
  return since < 0 ? 0 : (d - since) / 7;
}

int types_with(const Game& g, bool treasure) {
  int n = 0;
  for (int type = 0; type < kActivityTypeCount && type < kActivityTypeSlots; type++)
    n += treasure ? g.state.souvenirs[type] != 0 : g.state.best_minutes[type] > 0;
  return n;
}

int glasses_before_noon(const DayLog& log) {
  return (int)std::count_if(log.glass_minutes.begin(), log.glass_minutes.end(), [](int m) { return m < 12 * 60; });
}

int tasks_on_time_today(const Game& g, int d) {
  int n = 0;
  for (const Task& task : g.state.tasks) n += task.on_time && task.done_day == d;
  return n;
}

const TrophyRule kRules[] = {
    // ---- Expeditions (exercise trips)
    {"first_steps", "First Steps", "Reach a checkpoint on an expedition", B, 0, 1,
     [](const Game&, const Totals& t, int) { return times(t, Source::Checkpoint); }},
    {"treasure_hunter", "Treasure Hunter", "Find an expedition's treasure", B, 0, 1,
     [](const Game&, const Totals& t, int) { return times(t, Source::Treasure); }},
    {"meadow_regular", "Meadow Regular", "Reach 25 checkpoints", B, 0, 25,
     [](const Game&, const Totals& t, int) { return times(t, Source::Checkpoint); }},
    {"forest_ranger", "Forest Ranger", "Reach 100 checkpoints", S, 0, 100,
     [](const Game&, const Totals& t, int) { return times(t, Source::Checkpoint); }},
    {"mountain_goat", "Mountain Goat", "Reach 250 checkpoints", G, 0, 250,
     [](const Game&, const Totals& t, int) { return times(t, Source::Checkpoint); }},
    {"hoarder", "Hoarder", "Find the treasure 10 times", S, 0, 10,
     [](const Game&, const Totals& t, int) { return times(t, Source::Treasure); }},
    {"legendary_explorer", "Legendary Explorer", "Find the treasure 50 times", G, 0, 50,
     [](const Game&, const Totals& t, int) { return times(t, Source::Treasure); }},
    {"double_trip", "Double Trip", "Find the treasure twice in one day", S, 0, 2,
     [](const Game& g, const Totals&, int d) { return today_times(g, d, Source::Treasure); }},
    {"treasure_week", "Treasure Week", "Find a treasure 7 days in a row", G, 0, 7,
     [](const Game& g, const Totals&, int d) {
       return days_in_a_row(g, d, [](const Game& g, int e) { return today_times(g, e, Source::Treasure) > 0; });
     }},
    {"every_path", "Every Path", "Find the treasure with each activity type", S, 0, 4,
     [](const Game& g, const Totals&, int) { return types_with(g, true); }},

    // ---- Focus sessions
    {"heads_down", "Heads Down", "Run a focus round to the end", B, 1, 1,
     [](const Game&, const Totals& t, int) { return t.focus_rounds; }},
    {"full_session", "Full Session", "4 focus rounds in a day without a skip", B, 1, 4,
     [](const Game& g, const Totals&, int d) {
       return today_times(g, d, Source::FocusSkip) ? 0 : g.day(d).pomodoro_rounds;
     }},
    {"in_the_zone", "In the Zone", "Tick off a session task in a focus round", B, 1, 1,
     [](const Game&, const Totals& t, int) { return times(t, Source::FocusTask); }},
    {"deep_worker", "Deep Worker", "Run 25 focus rounds to the end", S, 1, 25,
     [](const Game&, const Totals& t, int) { return t.focus_rounds; }},
    {"focus_master", "Focus Master", "Run 100 focus rounds to the end", G, 1, 100,
     [](const Game&, const Totals& t, int) { return t.focus_rounds; }},
    {"ten_hours_deep", "Ten Hours Deep", "10 hours in focus rounds", S, 1, 600,
     [](const Game&, const Totals& t, int) { return t.focus_minutes; }},
    {"focus_century", "Focus Century", "100 hours in focus rounds", G, 1, 6000,
     [](const Game&, const Totals& t, int) { return t.focus_minutes; }},
    {"marathon", "Marathon", "8 focus rounds in one day", S, 1, 8,
     [](const Game& g, const Totals&, int d) { return g.day(d).pomodoro_rounds; }},
    {"unbroken", "Unbroken", "5 days in a row with focus rounds and no skip", S, 1, 5,
     [](const Game& g, const Totals&, int d) {
       return days_in_a_row(g, d, [](const Game& g, int e) {
         return g.day(e).pomodoro_rounds > 0 && today_times(g, e, Source::FocusSkip) == 0;
       });
     }},
    {"task_crusher", "Task Crusher", "Tick off 25 session tasks in focus rounds", S, 1, 25,
     [](const Game&, const Totals& t, int) { return times(t, Source::FocusTask); }},
    {"working_week", "Working Week", "A focus round every day from Monday to Friday", G, 1, 5,
     [](const Game& g, const Totals&, int d) {
       int monday = d - weekday_of_day(d), n = 0;
       for (int e = monday; e <= std::min(d, monday + 4); e++) n += g.day(e).pomodoro_rounds > 0;
       return n;
     }},
    {"big_haul", "Big Haul", "A focus session with 4 round and 3 task bonuses", S, 1, 7,
     [](const Game& g, const Totals&, int) {
       const TripReport& r = g.state.pomodoro.report;
       return std::min(r.rounds, 4) + std::min(r.tasks, 3);
     }},

    // ---- Activity
    {"warm_up", "Warm Up", "Save your first activity", B, 2, 1,
     [](const Game&, const Totals& t, int) { return t.activities; }},
    {"goal_getter", "Goal Getter", "Meet the daily activity goal", B, 2, 1,
     [](const Game& g, const Totals&, int d) { return (int)(g.day(d).active_minutes >= g.state.activity_goal); }},
    {"twice_a_day", "Twice a Day", "Save two activities in one day", B, 2, 2,
     [](const Game& g, const Totals&, int d) { return g.day(d).activities; }},
    {"early_bird", "Early Bird", "Start an activity before 08:00", B, 2, 1,
     [](const Game& g, const Totals&, int d) {
       int first = g.day(d).first_activity_minute;
       return (int)(first >= 0 && first < 8 * 60);
     }},
    {"mix_it_up", "Mix It Up", "Try all four activity types", B, 2, 4,
     [](const Game& g, const Totals&, int) { return types_with(g, false); }},
    {"hour_of_power", "Hour of Power", "60 minutes in one activity", S, 2, 60,
     [](const Game& g, const Totals&, int) {
       return *std::max_element(g.state.best_minutes, g.state.best_minutes + kActivityTypeSlots);
     }},
    {"ten_hours", "Ten Hours", "10 hours of activity", B, 2, 600,
     [](const Game&, const Totals& t, int) { return t.active_minutes; }},
    {"fifty_hours", "Fifty Hours", "50 hours of activity", S, 2, 3000,
     [](const Game&, const Totals& t, int) { return t.active_minutes; }},
    {"hundred_hours", "Hundred Hours", "100 hours of activity", G, 2, 6000,
     [](const Game&, const Totals& t, int) { return t.active_minutes; }},
    {"hundred_sessions", "Hundred Sessions", "Save 100 activities", S, 2, 100,
     [](const Game&, const Totals& t, int) { return t.activities; }},
    {"week_warrior", "Week Warrior", "A 7-day activity streak", S, 2, 7,
     [](const Game& g, const Totals&, int) { return g.state.streaks.activity; }},
    {"month_of_motion", "Month of Motion", "A 30-day activity streak", G, 2, 30,
     [](const Game& g, const Totals&, int) { return g.state.streaks.activity; }},

    // ---- Weigh-ins and weight
    {"on_the_scale", "On the Scale", "Your first weigh-in", B, 3, 1,
     [](const Game& g, const Totals&, int) { return (int)g.state.weights.size(); }},
    {"weekly_ritual", "Weekly Ritual", "Weigh in every week for 4 weeks", B, 3, 4,
     [](const Game& g, const Totals&, int d) { return weeks_weighed_in_a_row(g, d); }},
    {"steady_habit", "Steady Habit", "Weigh in every week for 12 weeks", S, 3, 12,
     [](const Game& g, const Totals&, int d) { return weeks_weighed_in_a_row(g, d); }},
    {"year_on_the_scale", "Year on the Scale", "Weigh in every week for 52 weeks", G, 3, 52,
     [](const Game& g, const Totals&, int d) { return weeks_weighed_in_a_row(g, d); }},
    {"first_kilo", "First Kilo", "Your first 1 kg milestone", B, 3, 1,
     [](const Game& g, const Totals&, int) { return g.state.milestones; }},
    {"five_down", "Five Down", "5 kg milestones", S, 3, 5,
     [](const Game& g, const Totals&, int) { return g.state.milestones; }},
    {"ten_down", "Ten Down", "10 kg milestones", G, 3, 10,
     [](const Game& g, const Totals&, int) { return g.state.milestones; }},
    {"new_shape", "New Shape", "The cat moves up a body stage", S, 3, 1,
     [](const Game& g, const Totals&, int) { return g.state.shown_stage; }},
    {"on_track", "On Track", "A plan week that ends on target", B, 3, 1,
     [](const Game&, const Totals& t, int) { return times(t, Source::PlanWeek); }},
    {"plan_keeper", "Plan Keeper", "8 plan weeks on target", S, 3, 8,
     [](const Game&, const Totals& t, int) { return times(t, Source::PlanWeek); }},
    {"goal", "Goal!", "Reach your goal weight", P, 3, balance::kBodyStages - 1,
     [](const Game& g, const Totals&, int) { return g.state.shown_stage; }},
    {"holding_steady", "Holding Steady", "Stay within 1 kg of your goal for 4 weeks", G, 3, 4,
     [](const Game& g, const Totals&, int d) { return weeks_holding_goal(g, d); }},

    // ---- Vitamins
    {"first_dose", "First Dose", "Take your first vitamin", B, 4, 1,
     [](const Game&, const Totals& t, int) { return t.doses; }},
    {"pill_week", "Pill Week", "A 7-day vitamin streak", B, 4, 7,
     [](const Game& g, const Totals&, int) { return g.state.streaks.vitamins; }},
    {"punctual", "Punctual", "30 doses, tasks or weigh-ins on time", S, 4, 30,
     [](const Game&, const Totals& t, int) { return times(t, Source::OnTime); }},
    {"hundred_doses", "Hundred Doses", "Take 100 doses", S, 4, 100,
     [](const Game&, const Totals& t, int) { return t.doses; }},
    {"pill_month", "Pill Month", "A 30-day vitamin streak", S, 4, 30,
     [](const Game& g, const Totals&, int) { return g.state.streaks.vitamins; }},
    {"never_late", "Never Late", "30 days in a row with every dose within the hour", G, 4, 30,
     [](const Game& g, const Totals&, int d) {
       return days_in_a_row(g, d, [](const Game& g, int e) { return g.doses_on_time(e, 60); });
     }},
    {"hundred_days_strong", "Hundred Days Strong", "A 100-day vitamin streak", G, 4, 100,
     [](const Game& g, const Totals&, int) { return g.state.streaks.vitamins; }},
    {"year_of_doses", "Year of Doses", "Take 365 doses", G, 4, 365,
     [](const Game&, const Totals& t, int) { return t.doses; }},

    // ---- Water
    {"first_sip", "First Sip", "Log your first glass", B, 5, 1,
     [](const Game&, const Totals& t, int) { return t.glasses; }},
    {"topped_up", "Topped Up", "Meet the water goal", B, 5, 1,
     [](const Game& g, const Totals&, int d) { return (int)(g.day(d).glasses() >= g.state.water_goal); }},
    {"morning_splash", "Morning Splash", "Half the day's water before 12:00", B, 5, 1,
     [](const Game& g, const Totals&, int d) {
       return (int)(2 * glasses_before_noon(g.day(d)) >= g.state.water_goal);
     }},
    {"twenty_five_litres", "Twenty-Five Litres", "100 glasses", B, 5, 100,
     [](const Game&, const Totals& t, int) { return t.glasses; }},
    {"water_week", "Water Week", "A 7-day water streak", B, 5, 7,
     [](const Game& g, const Totals&, int) { return g.state.streaks.water; }},
    {"hydration_hero", "Hydration Hero", "The water goal and every bonus glass in a day", S, 5,
     balance::kWaterRewardExtra,
     [](const Game& g, const Totals&, int d) { return today_times(g, d, Source::BonusGlass); }},
    {"bathtub", "Bathtub", "500 glasses", S, 5, 500, [](const Game&, const Totals& t, int) { return t.glasses; }},
    {"water_month", "Water Month", "A 30-day water streak", S, 5, 30,
     [](const Game& g, const Totals&, int) { return g.state.streaks.water; }},
    {"reservoir", "Reservoir", "2,000 glasses", G, 5, 2000,
     [](const Game&, const Totals& t, int) { return t.glasses; }},
    {"water_century", "Water Century", "A 100-day water streak", G, 5, 100,
     [](const Game& g, const Totals&, int) { return g.state.streaks.water; }},

    // ---- Tasks
    {"done", "Done!", "Finish your first task", B, 6, 1, [](const Game&, const Totals& t, int) { return t.tasks; }},
    {"list_cleared", "List Cleared", "Finish every task of the day (2 or more)", B, 6, 1,
     [](const Game&, const Totals& t, int) { return times(t, Source::ClearList); }},
    {"ahead_of_time", "Ahead of Time", "Finish a task by its time", B, 6, 1,
     [](const Game& g, const Totals&, int d) { return tasks_on_time_today(g, d); }},
    {"fifty_done", "Fifty Done", "Finish 50 tasks", B, 6, 50,
     [](const Game&, const Totals& t, int) { return t.tasks; }},
    {"busy_day", "Busy Day", "Finish 8 tasks in one day", S, 6, 8,
     [](const Game& g, const Totals&, int d) { return g.day(d).tasks_done; }},
    {"tidy_week", "Tidy Week", "A 7-day task streak", S, 6, 7,
     [](const Game& g, const Totals&, int) { return g.state.streaks.tasks; }},
    {"punctual_pro", "Punctual Pro", "100 doses, tasks or weigh-ins on time", S, 6, 100,
     [](const Game&, const Totals& t, int) { return times(t, Source::OnTime); }},
    {"two_fifty", "Two-Fifty", "Finish 250 tasks", S, 6, 250,
     [](const Game&, const Totals& t, int) { return t.tasks; }},
    {"tidy_month", "Tidy Month", "A 30-day task streak", G, 6, 30,
     [](const Game& g, const Totals&, int) { return g.state.streaks.tasks; }},
    {"thousand_things", "Thousand Things", "Finish 1,000 tasks", G, 6, 1000,
     [](const Game&, const Totals& t, int) { return t.tasks; }},

    // ---- All-round
    {"perfect_day", "Perfect Day", "Your first Perfect Day", B, 7, 1,
     [](const Game&, const Totals& t, int) { return t.perfect_days; }},
    {"boss_slayer", "Boss Slayer", "Beat a weekly boss", S, 7, 1,
     [](const Game& g, const Totals&, int) { return g.state.boss.defeated; }},
    {"top_of_the_class", "Top of the Class", "An A on the Sunday report card", S, 7, 1,
     [](const Game& g, const Totals&, int d) {
       return (int)(weekday_of_day(d) == balance::kReportCardWeekday && g.week_report(d).grade == 'A');
     }},
    {"perfect_week", "Perfect Week", "7 Perfect Days in a row", G, 7, 7,
     [](const Game& g, const Totals&,
        int d) { return days_in_a_row(g, d, [](const Game& g, int e) { return g.day(e).perfect; }); }},
    {"old_friends", "Old Friends", "The cat turns one year old", G, 7, 365,
     [](const Game& g, const Totals&, int d) { return d - day_of(g.state.adopted_at); }},
    {"completionist", "Completionist", "Win every other trophy", P, 7, 79,
     [](const Game& g, const Totals&, int) { return g.trophies_won(); }},
};
constexpr int kRuleCount = (int)(sizeof(kRules) / sizeof(kRules[0]));
static_assert(kRuleCount <= kTrophySlots, "more trophies than State::trophy_day has room for");

const char* const kShelves[] = {"Expeditions", "Focus", "Activity", "Weight",
                                "Vitamins",    "Water", "Tasks",    "All-round"};

void add_day(Totals& t, const DayLog& log) {
  t.glasses += log.glasses();
  for (int minute : log.vit_minutes) t.doses += minute >= 0;
  t.tasks += log.tasks_done;
  t.active_minutes += log.active_minutes;
  t.activities += log.activities;
  t.focus_rounds += log.pomodoro_rounds;
  t.focus_minutes += log.pomodoro_minutes;
  t.perfect_days += log.perfect;
  for (int i = 0; i < kSourceCount; i++) t.times[i] += log.earned.times[i];
}

} // namespace

const int kTrophyCount = kRuleCount;
const int kTrophyShelves = (int)(sizeof(kShelves) / sizeof(kShelves[0]));

TrophyInfo trophy_info(int trophy) {
  if (trophy < 0 || trophy >= kRuleCount) return {};
  const TrophyRule& r = kRules[trophy];
  return {r.key, r.name, r.how, r.tier, r.shelf, r.need};
}

const char* trophy_shelf_name(int shelf) {
  return shelf >= 0 && shelf < kTrophyShelves ? kShelves[shelf] : "";
}

int find_trophy(const std::string& key) {
  for (int i = 0; i < kRuleCount; i++)
    if (key == kRules[i].key) return i;
  return -1;
}

Totals Game::totals() const {
  Totals t = state.lifetime;
  for (const auto& [d, log] : state.days) add_day(t, log);
  return t;
}

// A day about to be forgotten: what it did goes into the lifetime totals (game.cpp, tick()).
void Game::archive_day(const DayLog& log) {
  add_day(state.lifetime, log);
}

bool Game::trophy_won(int trophy) const {
  return trophy >= 0 && trophy < kRuleCount && state.trophy_day[trophy] >= 0;
}

int Game::trophies_won() const {
  int n = 0;
  for (int i = 0; i < kRuleCount; i++) n += state.trophy_day[i] >= 0;
  return n;
}

int Game::trophy_progress(int trophy, Time now) const {
  if (trophy < 0 || trophy >= kRuleCount) return 0;
  if (trophy_won(trophy)) return kRules[trophy].need;
  return std::clamp(kRules[trophy].have(*this, totals(), day_of(now)), 0, kRules[trophy].need);
}

// Wins every trophy whose goal is now reached (the last, Completionist, after the others).
void Game::check_trophies(int d) {
  Totals t = totals();
  for (int i = 0; i < kRuleCount; i++) {
    if (state.trophy_day[i] >= 0 || kRules[i].have(*this, t, d) < kRules[i].need) continue;
    state.trophy_day[i] = d;
    earn(Source::Trophy, d, balance::kTrophyRewards[(int)kRules[i].tier]);
    emit(EventType::TrophyWon, i, kRules[i].name);
  }
}

// After an undo of something done on day d: a trophy won since that no longer holds is taken back, with its reward
// (on the day it was won). Completionist is the last, so it is looked at after the trophies it counts.
void Game::recheck_trophies(int d) {
  Totals t = totals();
  for (int i = 0; i < kRuleCount; i++) {
    int won = state.trophy_day[i];
    if (won < d || kRules[i].have(*this, t, won) >= kRules[i].need) continue;
    state.trophy_day[i] = -1;
    unearn(Source::Trophy, won, balance::kTrophyRewards[(int)kRules[i].tier]);
  }
}

} // namespace pet
