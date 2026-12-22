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
  int pomodoro_rounds = 0;        // focus-session rounds finished today
  int pomodoro_minutes = 0;       // minutes those rounds lasted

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

// ============================================================ Expedition reports
// What an expedition did and brought back, for the summary card on Home.
struct TripReport {
  int minutes = 0;                 // exercise minutes (exercise trip) or focus minutes (focus session)
  int rounds = 0;                  // focus rounds that earned a bonus
  int tasks = 0;                   // session tasks that earned a bonus
  int skips = 0;                   // focus rounds skipped
  bool failed = false;             // an exercise trip cut short
  int xp = 0, coins = 0;           // bonuses still held (a skipped focus round takes them all back)
  int damage = 0;                  // ... and the boss damage they did
  int lost_xp = 0, lost_coins = 0; // penalties for skipped focus rounds
  int checkpoints = 0;             // exercise trip: checkpoints reached before the treasure
  bool treasure = false;           // ... the treasure at the end of the trip found
  int extra_miles = 0;             // ... extra miles after it
  int souvenir = -1;               // ... the souvenir the treasure brought home (-1 = none, or coins instead)
  bool best = false;               // ... a new personal best for the activity type
};

// Which report Home shows until it is tapped away. Saved as a number: add new ones at the end.
enum class TripKind { None, Exercise, Focus };

// ============================================================ Focus expedition (while exercising)
// Room for this many activity types in the records below (there are 4 now); saved as lists, so more can come.
constexpr int kActivityTypeSlots = 8;

struct Focus {
  bool active = false; // for the whole activity: checkpoints, the treasure, then extra miles
  int type = 0;        // the activity type: which theme the trip has
  Time start = 0, end = 0;
  int completed = 0;
  TripReport report; // this trip's so far (or the last one's): its loot and the checkpoints reached
};

// ============================================================ Focus sessions (a pomodoro timer)
// Focus rounds with breaks between them. While a round runs the Focus page is a red "busy" sign; in a break it
// is green. The phase is saved as a number: add new ones at the end.
enum class PomodoroPhase { Off, Focus, Break };

// A task from the main list picked for the session. round 0 = for the whole session, n = for focus round n only.
struct PomodoroTask {
  int task_id = 0;
  int round = 0;
};

struct Pomodoro {
  // Settings
  int focus_minutes = balance::kPomodoroFocusMin;
  int break_minutes = balance::kPomodoroBreakMin;          // 0 = no short breaks
  int long_break_minutes = balance::kPomodoroLongBreakMin; // 0 = no long breaks
  int long_break_every = balance::kPomodoroLongBreakEvery; // a long break after every this many rounds
  int rounds = balance::kPomodoroRounds;                   // focus rounds in a session; 0 = until stopped
  // The session
  PomodoroPhase phase = PomodoroPhase::Off;
  int round = 0;                   // the focus round running, or the one just finished during a break or after the
                                   // session (from 1)
  int session_rounds = 0;          // rounds in this session: `rounds` when it starts, plus any added (0 = no end)
  Time phase_start = 0;            // when this phase began
  Time phase_end = 0;              // when it ends (moved on by the time spent paused)
  Time paused_at = 0;              // 0 while running
  std::vector<PomodoroTask> tasks; // kept between sessions: plan the next one before starting it
  // The session's expedition
  TripReport report;               // this session's (or the last one's)
  std::vector<int> bonus_task_ids; // tasks that earned a bonus this session, so undoing one takes it back
  int check_in_round = 0;          // a finished round whose check-in may still earn task bonuses (0 = none)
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
  bool turn_screen = true; // the picture turns to stay upright, whichever way the device is held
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
  Pomodoro pomodoro;
  TripKind trip_unread = TripKind::None; // an expedition report Home shows until tapped
  int best_minutes[kActivityTypeSlots] = {}; // the longest session of each activity type (personal bests)
  uint32_t souvenirs[kActivityTypeSlots] = {}; // bits: the souvenirs found from each type's expedition
  Settings settings;
};

} // namespace pet
