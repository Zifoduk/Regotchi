// All the data the game keeps, grouped by feature. This is exactly what gets saved
// (see save.cpp), so if you add a field here, add it to save.cpp too.
//
// Read it from anywhere as game.state. Change it only by calling Game's functions
// (game.hpp), so that rewards, events and saving all stay correct.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "game/balance.hpp"
#include "game/time_util.hpp"

namespace pet {

// Some small on/off lists are stored as the bits of one number:
// bit 0 is item 0, bit 1 is item 1, and so on.
inline bool bit_is_set(uint32_t bits, int i) {
  return ((bits >> i) & 1u) != 0;
}
inline void set_bit(uint32_t& bits, int i) {
  bits |= 1u << i;
}

// ============================================================ One game day
// Everything that happened on one game day. A game day runs 04:00 to 04:00 (see
// time_util.hpp), so a "minute" in here is a day_minute(): 00:30 after midnight is 24*60+30.
struct DayLog {
  std::vector<int> glass_minutes; // when each glass of water was drunk
  std::vector<int> vit_minutes;   // one entry per vitamin: when it was taken, -1 = not taken yet
  int active_minutes = 0;         // minutes of timed activity
  int activities = 0;             // number of activity sessions saved
  int first_activity_minute = -1;
  int activity_xp = 0; // XP earned from activity today (it has a daily cap)
  int tasks_done = 0;
  int pets = 0;              // times the cat was stroked or played with
  int coins = 0;             // coins earned today (Perfect Day doubles them)
  uint32_t quests_done = 0;  // bits: which of today's quests are done
  uint32_t vit_reminded = 0; // bits: which vitamins we already reminded about
  bool perfect = false;      // all four daily goals met
  bool weighed = false;
  bool checked_in = false; // the user did something today (gives bond)
  bool weigh_reminded = false;
  bool goals_closed = false;      // streaks already worked out for this day
  uint32_t water_reminded = 0;    // bits: the hours (9 = 09:00 ...) we already reminded about water
  bool activity_reminded = false; // the daily activity reminder has gone off
  int gifts_found = 0;            // mystery gifts the cat found today (there is a daily limit)

  int glasses() const { return (int)glass_minutes.size(); }
  bool took_vitamin(int i) const { return i < (int)vit_minutes.size() && vit_minutes[i] >= 0; }
};

// ============================================================ Vitamins
struct Vitamin {
  std::string name;
  int minute; // time of day it is due
};

// ============================================================ Weight
struct WeightEntry {
  int day;
  float kg;
};

enum class PlanMode { Pace, TargetDate };

// The weight-loss plan: a straight line from the start weight down to the goal.
struct WeightPlan {
  PlanMode mode = PlanMode::Pace;
  float pace = 0;      // kg per week the user chose (Pace mode)
  int target_day = -1; // game day the user chose (TargetDate mode)
  int start_day = -1;  // -1 = no plan yet (it starts at the first weigh-in)
  float start_kg = 0;
};

// ============================================================ Tasks
struct Task {
  int id = 0;
  std::string title;
  int day = -1;        // game day it is for; -1 = no date (shows until done)
  int due_minute = -1; // day_minute it is due; -1 = no time
  int done_day = -1;   // game day it was completed; -1 = still open
  bool reminded = false;
};

// ============================================================ Activity
// A live activity timer. Time spent paused is not counted.
struct ActivitySession {
  bool active = false;
  int type = 0; // index into kActivityTypes
  Time start = 0;
  Time paused_at = 0;    // 0 while running
  Time paused_total = 0; // seconds spent paused before the current pause
};

// ============================================================ Alarm
struct Alarm {
  bool enabled = false;
  int minute = 7 * 60;      // time of day it rings
  uint8_t days_mask = 0x1F; // bits: which weekdays it rings on (bit 0 = Monday); default Mon-Fri
  Time snooze_until = 0;    // 0 = not snoozing
  Time rang_at = 0;
  int last_fired_day = -1; // calendar day it last rang, so it rings once a day
  bool ringing = false;
};

// ============================================================ Focus expedition
struct Focus {
  bool active = false;
  Time start = 0, end = 0;
  int completed = 0;
};

// ============================================================ Rewards
struct Streaks {
  int water = 0, vitamins = 0, activity = 0, tasks = 0; // days in a row each goal was met
  int overall = 0;                                      // days in a row with at least 3 of the 4 goals
  int best_overall = 0;
  int freezes = 0; // each one saves the overall streak once
};

struct Boss {
  int week = -1; // which week this boss belongs to
  int hp = 0;
  int max_hp = 0;
  int defeated = 0;
};

// ============================================================ The cat's room
// The room on Home has a few spots, each holding at most one item. Items are numbered by their place in
// kRoomItems (features/room.cpp); that order is saved, so new items only ever go at the end of the list.
// The spots are saved in this order too: add new ones at the end.
enum class RoomSpot { WallLeft, WallRight, Floor, Rug };
constexpr int kRoomSpots = 4;

struct Room {
  uint32_t owned = 0;                        // bits: which items the user has
  int placed[kRoomSpots] = {-1, -1, -1, -1}; // the item in each spot, -1 = empty
  int gifts_waiting = 0;                     // wrapped presents on the floor, not opened yet
  int gifts_opened = 0;                      // presents opened so far (picks what the next one holds)
};

// ============================================================ Device settings
// kSoundReminder: the notification chime for reminders (water, vitamins, weigh-in, activity, tasks).
enum SoundGroup { kSoundAlarm, kSoundTouch, kSoundMisc, kSoundReminder, KSoundGroupCount };
struct Settings {
  bool sound = true;
  int volume[KSoundGroupCount] = {80, 50, 100, 100};
  int brightness = balance::kDefaultBrightness; // 1 .. balance::kBrightnessLevels
  int focus_minutes = 25;
};

// ============================================================ Everything
struct State {
  Time adopted_at = 0;
  int last_day = 0;           // the last game day tick() has seen
  std::map<int, DayLog> days; // day number -> what happened that day

  // Goals
  int water_goal = 0;    // glasses a day
  int activity_goal = 0; // minutes a day
  std::vector<Vitamin> vitamins;

  // Reminder times (time of day). Set here, not in new_game(), so older saves get them too.
  int weigh_in_minute = balance::kWeighInReminderMin;
  int activity_minute = balance::kDefaultActivityReminderMin;

  // Weight
  std::vector<WeightEntry> weights; // one per day, oldest first
  float start_kg = 0, goal_kg = 0, best_avg = 0;
  int shown_stage = 0;     // body shape the cat shows now (0 .. balance::kBodyStages-1)
  int stage_step_day = -1; // the day it last changed (it changes at most once a day)
  int milestones = 0;      // whole kilograms lost so far
  WeightPlan plan;

  // Tasks
  std::vector<Task> tasks;
  int next_task_id = 1;

  // Activity
  ActivitySession activity;
  int last_activity_type = 0;

  // Rewards
  int xp = 0, level = 1, coins = 0, bond = 0;
  Streaks streaks;
  Boss boss;
  Room room;

  // Other
  Alarm alarm;
  Focus focus;
  Settings settings;
};

} // namespace pet
