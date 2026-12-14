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
  Drank, UndidDrink, PillTaken, ActivityLogged, WeightLogged, TaskDone, Petted, Played,
  LevelUp, QuestDone, PerfectDay, StreakFreezeUsed, StreakFreezeEarned,
  WeightMilestone, StageChanged, NewBestShape, BossDefeated, NewBoss,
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

struct Quest { int kind; const char* text; bool done; };

struct WeightInfo {
  bool has_data = false;
  float latest = 0, avg7 = 0, start = 0, goal = 0, best_avg = 0, lost = 0;
  int target_stage = 0, shown_stage = 0;
  bool weigh_in_due = true;
  int days_since = -1;
};

struct ActivityPreset { const char* name; int minutes; };
extern const ActivityPreset kActivityPresets[];
extern const int kActivityPresetCount;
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
  std::vector<Task> tasks;
  int next_task_id = 1;
  Alarm alarm;
  Focus focus;
  Boss boss;
  std::map<int, DayLog> days;
};

class Game {
 public:
  State st;

  void new_game(Time now);
  std::string serialize() const;
  bool deserialize(const std::string& text);  // false on unknown/broken data

  // Call about once a second: day rollover, reminders, alarm, focus timer.
  void tick(Time now);

  // ---- actions (each may queue events)
  void drink(Time now);
  bool undo_drink(Time now);
  void take_vitamin(int index, Time now);
  void log_activity(int preset, Time now);
  void log_weight(float kg, Time now);
  int add_task(const std::string& title, int day, int due_minute);
  void complete_task(int id, Time now);
  void pet(Time now);
  void play(Time now);
  void focus_start(Time now);
  void focus_abort(Time now);
  void alarm_dismiss(Time now);
  void alarm_snooze(Time now);
  void set_alarm(bool enabled, int minute);
  void set_weight_goal(float kg);

  // ---- queries
  Stats stats(Time now) const;
  Mood mood(Time now) const;
  bool is_night(Time now) const;
  LifeStage life_stage(Time now) const;
  int bond_level() const;
  WeightInfo weight(Time now) const;
  std::vector<Quest> quests(Time now) const;
  std::vector<const Task*> tasks_today(Time now) const;
  int xp_for_next_level() const;
  int vitamins_taken(Time now) const;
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
  float avg7(int d) const;
  bool quest_done(int kind, int d) const;
  std::vector<int> quest_kinds(int d) const;
  bool perfect(int d) const;
};

}  // namespace pet
