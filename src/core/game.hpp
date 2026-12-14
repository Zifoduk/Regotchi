// The game model: every rule about the cat, the trackers and the gamification.
// No graphics and no hardware here: the UI reads the state and calls actions,
// and every function takes the current time, so tests can drive it freely.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/time_util.hpp"

namespace pet {

enum class Mood { Idle, Happy, Active, Sleep, Sad, Sick };
enum class LifeStage { Kitten, Young, Adult, Elder };

struct Stats {
  int hydration = 0, energy = 0, health = 0, mood = 0;  // 0..100
  int average() const { return (hydration + energy + health + mood) / 4; }
};

enum class EventType {
  Drank, UndidDrink, PillTaken, VitaminUndone, WeightLogged, TaskDone, TaskUndone, Petted, Played,
  ActivityStarted, ActivityPaused, ActivityResumed, ActivityLogged, ActivityDiscarded, ActivityTooShort,
  ActivityCapped,
  LevelUp, QuestDone, PerfectDay, StreakFreezeUsed, StreakFreezeEarned,
  WeightMilestone, StageChanged, NewBestShape, PlanWeekMet, BossDefeated, NewBoss,
  VitaminDue, AlarmRinging, AlarmStopped, TaskDue, WeighInDue,
  FocusStarted, FocusDone, FocusFailed, NewDay,
};

struct Event {
  EventType type;
  int value = 0;
  std::string text;
};

// Everything that happened on one game day.
struct DayLog {
  std::vector<int> glass_minutes;  // day_minute of each glass
  std::vector<int> vit_minutes;    // per vitamin: day_minute taken, -1 = not taken
  int active_minutes = 0;
  int activities = 0;
  int first_activity_minute = -1;
  int activity_xp = 0;             // XP earned from activity today (capped)
  int tasks_done = 0;
  int pets = 0;
  int coins = 0;                   // coins earned today (for Perfect Day doubling)
  uint32_t quests_done = 0;        // bit per quest slot
  uint32_t vit_reminded = 0;       // bit per vitamin
  bool perfect = false;
  bool weighed = false;
  bool checked_in = false;
  bool weigh_reminded = false;
  bool goals_closed = false;       // streaks already evaluated for this day

  int glasses() const { return (int)glass_minutes.size(); }
};

struct Vitamin { std::string name; int minute; };
struct WeightEntry { int day; float kg; };

struct Task {
  int id = 0;
  std::string title;
  int day = -1;          // game day it is for; -1 = no date (shows until done)
  int due_minute = -1;   // day_minute it is due; -1 = no time
  int done_day = -1;     // game day it was completed; -1 = open
  bool reminded = false;
};

struct Alarm {
  bool enabled = false;
  int minute = 7 * 60;
  uint8_t days_mask = 0x1F;  // bit 0 = Monday; default weekdays
  Time snooze_until = 0;
  Time rang_at = 0;
  int last_fired_day = -1;
  bool ringing = false;
};

struct Streaks {
  int water = 0, vitamins = 0, activity = 0, tasks = 0, overall = 0;
  int best_overall = 0;
  int freezes = 0;
};

struct Focus { bool active = false; Time start = 0, end = 0; int completed = 0; };
struct Boss { int week = -1; int hp = 0; int max_hp = 0; int defeated = 0; };

// A live activity timer. Paused time is not counted.
struct ActivitySession {
  bool active = false;
  int type = 0;
  Time start = 0;
  Time paused_at = 0;     // 0 while running
  Time paused_total = 0;  // seconds spent paused before the current pause
};

enum class PlanMode { Pace, TargetDate };

// The weight-loss programme: a straight line from the start weight to the goal.
struct WeightPlan {
  PlanMode mode = PlanMode::Pace;
  float pace = 0;           // kg per week the user chose (Pace mode)
  int target_day = -1;      // game day the user chose (TargetDate mode)
  int start_day = -1;       // -1 = no plan yet (starts at the first weigh-in)
  float start_kg = 0;
};

struct Settings {
  bool sound = true;
  int brightness = 4;       // 1..balance::kBrightnessLevels
  int focus_minutes = 25;
};

struct Quest { int kind; const char* text; bool done; };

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
  float pace = 0;            // effective kg/week after the safety cap
  bool capped = false;       // the chosen date needed an unsafe pace
  int goal_day = -1;         // day the line reaches the goal
  float planned_today = 0;   // where the line is today
  float diff = 0;            // 7-day average minus the plan line (negative = ahead)
  int status = 0;            // -1 behind, 0 on track, +1 ahead
  int week_end_day = -1;
  float week_target = 0;     // plan line at the end of this plan week
  int weeks_total = 0;       // completed plan weeks with data
  int weeks_met = 0;
};

extern const char* const kActivityTypes[];
extern const int kActivityTypeCount;
const char* boss_name(int week);

// Saved state. Public so the UI and tests can read it; change it through Game.
struct State {
  Time adopted_at = 0;
  int last_day = 0;                   // last game day processed by tick()
  int water_goal = 0;
  int activity_goal = 0;
  int xp = 0, level = 1, coins = 0, bond = 0;
  Streaks streaks;
  std::vector<Vitamin> vitamins;
  std::vector<WeightEntry> weights;   // one per day, oldest first
  float start_kg = 0, goal_kg = 0, best_avg = 0;
  int shown_stage = 0, stage_step_day = -1, milestones = 0;
  WeightPlan plan;
  std::vector<Task> tasks;
  int next_task_id = 1;
  Alarm alarm;
  Focus focus;
  Boss boss;
  ActivitySession activity;
  int last_activity_type = 0;
  Settings settings;
  std::map<int, DayLog> days;
};

class Game {
 public:
  State st;

  void new_game(Time now);
  std::string serialize() const;
  bool deserialize(const std::string& text);  // false on unknown/broken data

  // Call about once a second: day rollover, reminders, alarm, timers.
  void tick(Time now);

  // ---- water and vitamins
  void drink(Time now);
  bool undo_drink(Time now);
  void take_vitamin(int index, Time now);
  int take_next_vitamin(Time now);           // index taken, or -1 if all are taken
  void undo_vitamin(int index, Time now);
  int next_vitamin(Time now) const;          // first untaken dose, -1 if none
  bool vitamin_due(Time now) const;          // an untaken dose's time has come

  // ---- activity timer
  void activity_start(int type, Time now);
  void activity_pause(Time now);
  void activity_resume(Time now);
  int activity_finish(Time now);             // minutes saved (0 if too short)
  void activity_discard(Time now);
  int activity_elapsed(Time now) const;      // seconds, pauses excluded
  bool activity_running() const { return st.activity.active && st.activity.paused_at == 0; }

  // ---- weight
  void log_weight(float kg, Time now);
  void set_weight_goal(float kg, Time now);
  void set_plan_mode(PlanMode mode, Time now);
  void set_plan_pace(float kg_per_week, Time now);
  void set_plan_target_day(int day, Time now);
  // 7-day average as of that day. mean_day: the average date of the weigh-ins it covers
  // (the average lags behind today, so compare it with the plan line at that date).
  float avg7_at(int day, bool* has_data = nullptr, float* mean_day = nullptr) const;
  float plan_kg_at(float day) const;  // the plan line

  // ---- tasks
  int add_task(const std::string& title, int day, int due_minute);
  void complete_task(int id, Time now);
  void undo_task(int id, Time now);

  // ---- the cat
  void pet(Time now);
  void play(Time now);
  void focus_start(Time now);
  void focus_abort(Time now);
  void focus_cancel();  // quietly, no event: the trip was started by mistake

  // ---- alarm and settings
  void alarm_dismiss(Time now);
  void alarm_snooze(Time now);
  void set_alarm(bool enabled, int minute);
  void set_alarm_days(uint8_t mask);
  void set_water_goal(int glasses);
  void set_activity_goal(int minutes);
  void set_vitamin_minute(int index, int minute);
  void set_focus_minutes(int minutes);
  void set_sound(bool on);
  void set_brightness(int level);

  // ---- queries
  Stats stats(Time now) const;
  Mood mood(Time now) const;
  bool is_night(Time now) const;
  LifeStage life_stage(Time now) const;
  int bond_level() const;
  WeightInfo weight(Time now) const;
  PlanInfo plan(Time now) const;
  std::vector<Quest> quests(Time now) const;
  std::vector<const Task*> tasks_today(Time now) const;
  const Task* next_task(Time now) const;     // first open task today, nullptr if none
  int xp_for_next_level() const;
  int vitamins_taken(Time now) const;
  int active_minutes_today(Time now) const;  // includes a running session started today
  int daily_goals_met(int day) const;
  const DayLog& day(int d) const;  // empty log if nothing happened that day

  std::vector<Event> take_events();
  bool dirty = false;  // set when state changed and should be saved

 private:
  std::vector<Event> events_;

  DayLog& log(int d);
  void emit(EventType t, int value = 0, std::string text = {});
  void reward(int d, int xp, int coins, int damage);
  void check_goals(Time now);
  void close_day(int d);
  void update_stage(Time now);
  void update_boss(int d);
  void restart_plan(Time now);
  float avg7(int d) const;
  bool quest_done(int kind, int d) const;
  std::vector<int> quest_kinds(int d) const;
  bool perfect(int d) const;
  bool plan_week_met(int end_day) const;
};

}  // namespace pet
