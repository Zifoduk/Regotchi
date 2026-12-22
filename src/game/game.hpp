// The game: every rule about the cat, the habit trackers and the rewards.
//
// There are no graphics and no hardware in here. The UI reads game.state and the
// "questions" below, and calls the "actions" when the user does something.
// Every function takes the current time (now), so tests can jump through time freely.
//
// The Game class is one object, but its code is split by feature: the comment above
// each group says which file in src/game/features/ holds that group's code.
#pragma once
#include <string>
#include <vector>

#include "game/balance.hpp"
#include "game/events.hpp"
#include "game/state.hpp"
#include "game/time_util.hpp"

namespace pet {

// ============================================================ Answers the game gives
// Small structs returned by the "question" functions of Game.

// A task picked for a focus session (Game::pomodoro_tasks).
struct SessionTask {
  const Task* task;
  int round; // 0 = for the whole session, n = for focus round n
};

// Thirsty, Heavy, Unwell and Restless are the sad faces for an ignored reminder (see Ignored).
enum class Mood { Idle, Happy, Active, Sleep, Sad, Sick, Thirsty, Heavy, Unwell, Restless };
enum class LifeStage { Kitten, Young, Adult, Elder };

// The cat's four stats, each 0..100.
struct Stats {
  int hydration = 0, energy = 0, health = 0, mood = 0;
  int average() const { return (hydration + energy + health + mood) / 4; }
};

// Why the cat's stats are what they are, and what would raise them (the Cat page).
struct CatReport {
  Mood mood = Mood::Idle;
  Stats stats;                   // as stats() gives them, an overdue weigh-in's cut included
  bool weigh_in_overdue = false; // every stat is cut by balance::kOverduePenalty until you weigh in
  bool tasks_cleared = false;    // every task today done: the cat is happy whatever its stats
  // Hydration
  int glasses = 0, water_goal = 0;
  int glasses_behind = 0; // glasses to drink now to be back on today's schedule
  // Energy
  int active_minutes = 0;    // today, a running session included
  int yesterday_minutes = 0; // half of these count today
  int activity_goal = 0;
  int minutes_to_full = 0; // more minutes today for full energy
  // Health (the numbers below leave out an overdue weigh-in)
  int missed_doses = 0; // vitamin doses missed in the last 7 days, today's late ones included
  int missed_days = 0;  // days among those with a dose missed
  int late_today = 0;   // doses today past balance::kVitaminGraceMin: taking them now still counts
  int days_to_well = 0; // days of taking every dose, today first, until the cat is no longer sick (0 = today's do)
  int days_to_full = 0; // ... until health is back to 100
  // Mood
  int tasks_done = 0, tasks = 0;
  int pets = 0;        // strokes today
  int pets_wanted = 0; // strokes in a day that give the whole affection bonus
};

// Reminders the user has let slide: each is true from a while after its reminder until it is done.
// All are false during quiet hours.
struct Ignored {
  bool water = false;    // no glass within balance::kWaterIgnoredMin of this hour's reminder
  bool vitamin = false;  // a dose untaken balance::kVitaminIgnoredMin after its reminder
  bool weigh_in = false; // not weighed balance::kWeighInIgnoredMin after the daily reminder
  bool activity = false; // goal not met balance::kActivityIgnoredMin after the reminder, and no timer running
  bool any() const { return water || vitamin || weigh_in || activity; }
};

struct Quest {
  int kind;
  const char* text;
  bool done;
};

// The ceremony the cat presents the first time the screen wakes in a part of the day (see ceremony()).
enum class Ceremony { None, Morning, Evening, Report };

// How one day went: the evening wrap-up.
struct DaySummary {
  bool water = false, vitamins = false, activity = false, tasks = false; // each daily goal met
  int goals_met = 0;                                                     // 0..4
  int quests_done = 0, quests = 0;
  int coins = 0; // coins earned that day
  bool perfect = false;
  bool streak_day = false; // enough goals met for the overall streak to grow when the day ends
};

// How the week (Monday to Sunday) has gone up to one day: the Sunday report card.
struct WeekReport {
  int days = 0;           // days of the week counted (not before the cat was adopted)
  int goals_met = 0;      // daily goals met on those days
  int goals_possible = 0; // 4 a day
  int perfect_days = 0;
  int coins = 0;    // coins earned on those days
  char grade = 'D'; // 'A' .. 'D' from the share of goals met (balance::kGrade...)
  bool boss_defeated = false;
  int boss_hp = 0, boss_max_hp = 0;
  const char* boss = ""; // the week's boss's name
};

// The 7-day average weight as of one day.
struct WeekAverage {
  bool has_data = false; // there is a weigh-in on or before that day
  float kg = 0;          // average of the weigh-ins in the 7 days up to that day
                         // (or the latest one before them, if there were none that week)
  float mean_day = 0;    // the average date of those weigh-ins. The average lags behind
                         // the day itself, so compare it with the plan line at this date.
};

struct WeightInfo {
  bool has_data = false;
  float latest = 0, avg7 = 0, start = 0, goal = 0, best_avg = 0, lost = 0;
  int target_stage = 0, shown_stage = 0;
  bool weigh_in_due = true;
  int days_since = -1;
};

struct PlanInfo {
  bool active = false;
  PlanMode mode = PlanMode::Pace;
  float pace = 0;          // kg/week actually used (after the safety cap)
  bool capped = false;     // the chosen date needed an unsafe pace
  int goal_day = -1;       // day the plan line reaches the goal
  float planned_today = 0; // where the plan line is today
  float diff = 0;          // 7-day average minus the plan line (negative = ahead)
  int status = 0;          // -1 behind, 0 on track, +1 ahead
  int week_end_day = -1;
  float week_target = 0; // plan line at the end of this plan week
  int weeks_total = 0;   // finished plan weeks with data
  int weeks_met = 0;
  bool has_trend = false;    // enough recent weigh-ins to see where you are heading
  float trend_pace = 0;      // kg/week you have really been losing lately (negative = gaining)
  float trend_kg = 0;        // where that trend line is today
  bool goal_reached = false; // the 7-day average is at or under the goal
  bool has_required = false; // the goal is not reached yet and its date is still to come
  float required_pace = 0;   // kg/week needed from your 7-day average to reach the goal on goal_day
  float required_kg = 0;     // where that line is today
};

// ============================================================ The cat's room
enum class Rarity { Common, Rare, Legendary };

// One thing that can go in the cat's room. The price and the level that unlocks it are in
// balance::kItemPrices, at the same index.
struct RoomItem {
  const char* key;  // a short id for the UI's picture ("rug_round" -> sprite "item_rug_round")
  const char* name; // shown in the shop
  RoomSpot spot;
  Rarity rarity;
};
extern const RoomItem kRoomItems[]; // features/room.cpp; the order is saved, so add new items at the end
extern const int kRoomItemCount;
const char* rarity_name(Rarity rarity);

// Names shown in the UI.
extern const char* const kActivityTypes[]; // "Walk", "Weights", ...
// Each activity type's expedition: what its checkpoints are and what it brings home (features/focus.cpp).
struct ExpeditionTheme {
  const char* journey;                                  // "Nature walk"
  const char* verb;                                     // what a checkpoint is: "reached", "beaten", "unlocked"
  const char* checkpoints[balance::kMaxCheckpoints];    // "Park gate", ...
  const char* treasure;                                 // "Hidden treasure"
  const char* extra;                                    // "Extra mile", "Bonus set", "Encore"
  const char* souvenirs[balance::kSouvenirsPerTheme];   // "Pine cone", ...
};
const ExpeditionTheme& expedition_theme(int type);

// What the exercise trip comes to next (Game::trail_next).
struct TrailNext {
  std::string name; // "Duck pond", "Hidden treasure", "Extra mile 2"
  int seconds = 0;  // of exercise until then
};
extern const int kActivityTypeCount;
const char* boss_name(int week);
const char* life_stage_name(LifeStage stage);

// ============================================================ The game
class Game {
 public:
  State state;             // all saved data: read it freely, change it through the functions below
  bool needs_save = false; // set whenever state changes; the app saves and clears it

  // ---- Game life (game.cpp)
  void new_game(Time now);
  void tick(Time now);              // call about once a second: new day, reminders, timers
  std::vector<Event> take_events(); // what happened since the last call (see events.hpp)
  const DayLog& day(int day) const; // what happened on a day (empty if nothing)
  void set_sound(bool on);
  void set_brightness(int level);
  void set_turn_screen(bool on);
  void set_volume(SoundGroup group, int percent);

  // ---- Saving (save.cpp)
  std::string serialize() const;
  bool deserialize(const std::string& text); // false if the text is broken or from an unknown version

  // ---- Water (features/water.cpp)
  void drink(Time now);
  bool undo_drink(Time now);                   // false if there was nothing to undo
  bool is_bonus_glass(int glass_number) const; // a glass past the goal that earns the bonus reward
  void set_water_goal(int glasses);

  // ---- Vitamins (features/vitamins.cpp)
  void take_vitamin(int index, Time now);
  int take_next_vitamin(Time now); // index taken, or -1 if all are taken
  void undo_vitamin(int index, Time now);
  int next_vitamin(Time now) const; // first untaken dose, -1 if none
  bool vitamin_due(Time now) const; // an untaken dose's time has come
  int vitamins_taken(Time now) const;
  void set_vitamin_minute(int index, int minute);

  // ---- Activity timer (features/activity.cpp)
  void activity_start(int type, Time now);
  void activity_pause(Time now);
  void activity_resume(Time now);
  int activity_finish(Time now); // minutes saved (0 if too short)
  void activity_discard(Time now);
  int activity_elapsed(Time now) const;     // seconds, pauses not counted
  bool activity_running() const;            // started and not paused
  int active_minutes_today(Time now) const; // includes a running session started today
  void set_activity_goal(int minutes);
  void set_activity_minute(int minute); // time of the daily reminder

  // ---- Weight (features/weight.cpp)
  void log_weight(float kg, Time now);
  void set_weight_goal(float kg, Time now);
  WeightInfo weight(Time now) const;
  WeekAverage weekly_average(int day) const;
  void set_weigh_in_minute(int minute); // time of the daily reminder

  // ---- Weight plan (features/weight_plan.cpp)
  void set_plan_mode(PlanMode mode, Time now);
  void set_plan_pace(float kg_per_week, Time now);
  void set_plan_target_day(int day, Time now);
  PlanInfo plan(Time now) const;
  float plan_kg_at(float day) const; // where the plan line is on a day

  // ---- Tasks (features/tasks.cpp)
  int add_task(const std::string& title, int day, int due_minute); // returns the new task's id
  void complete_task(int id, Time now);
  void undo_task(int id, Time now);
  std::vector<const Task*> tasks_today(Time now) const; // done, then late, then the rest; each by time
  const Task* next_task(Time now) const;                // first open task today, nullptr if none
  bool task_overdue(const Task& task, Time now) const;  // open, and balance::kTaskIgnoredMin past its time
  bool tasks_cleared(Time now) const;                   // today's list has tasks and every one is done

  // ---- The cat (features/cat.cpp)
  void pet(Time now);  // stroked on the screen
  void play(Time now); // device shaken
  Stats stats(Time now) const;
  Mood mood(Time now) const;
  CatReport cat_report(Time now) const; // the stats, what is behind each and what would raise it
  bool is_night(Time now) const;
  LifeStage life_stage(Time now) const;
  int bond_level() const;

  // ---- Focus expedition (features/focus.cpp): runs while an activity is timed
  void focus_start(Time now);                   // an activity started
  void focus_abort(Time now);                   // the activity ended: the trip is over, its loot is kept
  void focus_discard(Time now);                 // the activity was thrown away: all the trip's loot goes too
  int focus_trip_seconds() const;               // the trip's length in exercise seconds (to the treasure)
  int checkpoint_count() const;                 // checkpoints before the treasure
  int checkpoint_seconds(int checkpoint) const; // exercise seconds into the trip where checkpoint 1.. is
  TrailNext trail_next(Time now) const;         // the next checkpoint, the treasure or the next extra mile
  int souvenirs_found(int type) const;          // of balance::kSouvenirsPerTheme
  void focus_cancel();                          // quietly, no event
  int focus_seconds_left(Time now) const;       // exercise still needed to bring the cat home
  void set_focus_minutes(int minutes);

  // ---- Focus sessions, a pomodoro timer (features/pomodoro.cpp)
  void pomodoro_start(Time now);
  void pomodoro_pause(Time now);
  void pomodoro_resume(Time now);
  // Skip: a focus round ends now (it counts, for the minutes it ran) and the break starts; a break ends and the
  // next round starts. Not in the last round: that one only stops.
  void pomodoro_skip(Time now);
  bool pomodoro_can_skip() const;
  // Add rounds to this session (Continue, when a round ends). Once the session is over, starts it again with
  // the next round.
  void pomodoro_continue(int rounds, Time now);
  bool pomodoro_can_continue() const; // a session with an end that has run at least one round
  void pomodoro_stop(Time now);
  // Put a task in the session (round 0 = the whole session, n = focus round n only), or take it out (round -1).
  void pomodoro_set_task(int task_id, int round);
  int pomodoro_seconds_left(Time now) const;  // in this phase; 0 when no session runs
  bool pomodoro_busy() const;                 // a focus round is on (running or paused): the busy sign
  int pomodoro_task_round(int task_id) const; // its round in the session, -1 = not in it
  // The round a task picked now belongs to as "this round": the round running, the next one in a break, or
  // round 1 before a session starts.
  int pomodoro_planning_round() const;
  // What the Focus page lists: the session's tasks for now (this round's, earlier rounds' and the whole
  // session's), open ones first. Tasks set for a later round wait for it.
  std::vector<SessionTask> pomodoro_tasks() const;
  // What the session can be given: today's open tasks, then anything already in the session.
  std::vector<const Task*> pomodoro_candidates(Time now) const;
  void set_pomodoro_focus(int minutes);
  void set_pomodoro_break(int minutes);      // 0 = no short breaks
  void set_pomodoro_long_break(int minutes); // 0 = no long breaks
  void set_pomodoro_long_break_every(int rounds);
  void set_pomodoro_rounds(int rounds); // 0 = until stopped
  // The session's expedition: bonuses need focus rounds of balance::kPomodoroBonusMinMinutes or more.
  bool pomodoro_bonus_on() const;
  // The Focus check-in ticks a task off for the round that just ended: it earns that round's task bonus.
  void pomodoro_check_in_task(int task_id, Time now);
  void dismiss_trip_report(); // Home's summary card was tapped away

  // ---- Alarm (features/alarm.cpp)
  void alarm_dismiss(Time now);
  void alarm_snooze(Time now);
  void set_alarm(bool enabled, int minute);
  void set_alarm_days(uint8_t mask);

  // ---- Reminders: quiet hours and ignored reminders (features/reminders.cpp)
  bool quiet_hours(Time now) const; // 22:00 -> 09:00: no reminders, no sound but the alarm
  Ignored ignored(Time now) const;

  // ---- Rewards: XP, levels, coins, weekly boss (features/rewards.cpp)
  int xp_for_next_level() const;

  // ---- The cat's room: shop, level unlocks, mystery gifts (features/room.cpp)
  bool buy_item(int item, Time now); // false if it is locked, not sold, already owned or too dear
  void undo_buy(int item, Time now); // gives the coins back
  void place_item(int item);         // put an owned item in its spot (replacing what was there), or take it out
  void open_gift(Time now);          // unwrap a waiting present: a room item, or coins once every item is owned
  bool owns_item(int item) const;
  bool item_unlocked(int item) const;   // in the shop: sold, and the level is high enough
  int item_price(int item) const;       // coins; 0 = never sold
  int item_level(int item) const;       // the level that puts it in the shop
  int placed_item(RoomSpot spot) const; // -1 = empty
  int next_unlock() const;              // the next item a level-up puts in the shop, -1 if none are left

  // ---- Daily goals, quests and streaks (features/goals.cpp)
  std::vector<Quest> quests(Time now) const;
  int daily_goals_met(int day) const; // 0..4: water, vitamins, activity, tasks
  // The daily ceremonies: which one belongs to this time of day, and what they show.
  Ceremony ceremony(Time now) const;
  // True in the evening recap's part of the day: the wrap-up's (or the Sunday report card's), 21:00 to 04:00.
  bool recap_time(Time now) const;
  DaySummary day_summary(int day) const;
  WeekReport week_report(int day) const; // the week that `day` is in, from its Monday up to `day`

 private:
  std::vector<Event> events_;

  // game.cpp
  DayLog& edit_day(int day);                                       // a day's log, to change it (created if missing)
  void emit(EventType type, int value = 0, std::string text = {}); // record an event

  // The parts of tick() that belong to each feature (in that feature's file)
  void tick_water(Time now);
  void tick_vitamins(Time now);
  void tick_weigh_in_reminder(Time now);
  void tick_tasks(Time now);
  void tick_alarm(Time now);
  void tick_activity(Time now);
  void tick_activity_reminder(Time now);
  void tick_focus(Time now);
  void bring_home_souvenir(Time now); // features/focus.cpp: the treasure's souvenir (or coins)
  void tick_pomodoro(Time now);

  // features/pomodoro.cpp
  void pomodoro_begin_focus(int round, Time now);
  void pomodoro_end_session();
  void pomodoro_finish_focus(Time now, Time focused,
                             bool skipped); // the focus round is over: count it, then break or end
  void pomodoro_task_bonus(int task_id, Time now, bool from_check_in); // a session task was ticked off
  void pomodoro_undo_task_bonus(int task_id, Time now);                // undo_task
  int pomodoro_break_after(int round) const; // minutes of break after a focus round (0 = none)

  // features/reminders.cpp
  static int reminder_minute(int minute); // when a reminder set for `minute` goes off (after quiet hours)

  // features/weight.cpp
  float average_kg(int day) const;
  void update_body_stage(Time now);

  // features/weight_plan.cpp
  void restart_plan(Time now);
  bool plan_week_met(int end_day) const;
  void reward_plan_week(int day);

  // features/rewards.cpp
  void give_reward(int day, balance::Reward reward);
  void take_back_reward(int day, balance::Reward reward);
  void damage_boss(int day, int damage);
  void update_weekly_boss(int day);

  // features/room.cpp
  void find_gift(int day, uint32_t seed, int chance_percent); // maybe a present (daily limit)
  int pick_unowned_item(uint32_t seed, Rarity wanted) const;  // -1 if every item is owned
  void give_item(int item);                                   // own it, and place it if its spot is empty
  void announce_unlocks(int level);
  void drop_boss_loot(int week);

  // features/goals.cpp
  void check_goals(Time now);
  void close_day(int day);
  bool is_perfect_day(int day) const;
  std::vector<int> quest_kinds(int day) const;
  bool quest_is_done(int kind, int day) const;
};

} // namespace pet
