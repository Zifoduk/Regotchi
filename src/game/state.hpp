// All the data the game keeps, grouped by feature. This is exactly what gets saved
// (see save.cpp), so if you add a field here, add it to save.cpp too.
//
// Read it from anywhere as game.state. Change it only by calling Game's functions
// (game.hpp), so that rewards, events and saving all stay correct.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <new>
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

// ============================================================ Where the days are kept
// The days are the biggest part of the game's memory (kKeepDays of them, about 300 bytes each), made of many small
// blocks. On the board a small block would go to the scarce internal RAM, so the board sets day_memory to put them in
// PSRAM (platform/esp32/main). Elsewhere it stays empty: the usual heap. Either way they are freed with std::free,
// which takes both on the board, so blocks made before it was set are freed correctly too.
inline void* (*day_memory)(size_t bytes) = nullptr;

template <class T> struct DayAllocator {
  using value_type = T;
  DayAllocator() = default;
  template <class U> DayAllocator(const DayAllocator<U>&) {}
  T* allocate(size_t n) {
    void* block = day_memory ? day_memory(n * sizeof(T)) : nullptr;
    if (!block) block = std::malloc(n * sizeof(T));
    if (!block) throw std::bad_alloc();
    return static_cast<T*>(block);
  }
  void deallocate(T* block, size_t) { std::free(block); }
  template <class U> bool operator==(const DayAllocator<U>&) const { return true; }
};

// ============================================================ One game day
// Everything that happened on one game day. A game day runs 04:00 to 04:00 (see
// time_util.hpp), so a "minute" in here is a day_minute(): 00:30 after midnight is 24*60+30.
struct DayLog {
  std::vector<int, DayAllocator<int>> glass_minutes; // when each glass of water was drunk
  std::vector<int, DayAllocator<int>> vit_minutes;   // one entry per vitamin: when it was taken, -1 = not taken yet
  int active_minutes = 0;                            // minutes of timed activity
  int activities = 0;                                // number of activity sessions saved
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
  int perfect_coins = 0;          // the coins Perfect Day paid
  DayEarnings earned;             // each source's count today and the coins it paid (features/economy.cpp)
  int habit_coins = 0;            // coins habits earned today before the soft cap (balance::kSoftCapCoins)
  // The pantry (features/pantry.cpp)
  static constexpr int kNotFed = 0, kFedKibble = 1, kFedSpecial = 2;
  int fed = kNotFed;                  // today's meal: kibble, or a special meal instead of it
  bool hungry = false;                // the pantry was empty at mealtime
  Effect special_meal = Effect::None; // today's fish dinner or feast (one a day)
  Effect boost = Effect::None;        // today's boost (one a day)
  int mood_bonus = 0;                 // + mood today from meals and treats
  // Quest rerolls (features/shop_extras.cpp)
  int rerolls = 0;                  // quests swapped today
  int quest_swap[3] = {-1, -1, -1}; // the quest kind each slot was swapped for, -1 = the day's own
  uint32_t vit_on_time = 0;         // bits: the doses taken on time, which paid the on-time bonus
  int rested_xp_base = 0;           // habit XP paid today, which the rested bonus is worked out from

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
  bool on_time = false; // done by its time: it paid the on-time bonus (saved as a task_on_time line)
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
  int route = 0;       // ... and which of its expeditions: 0 = the first, 1 = the route bought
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
  // Bought in the shop (features/shop_extras.cpp)
  int freezes_bought = 0; // this month's
  int freeze_month = -1;  // the month (month_of_day) freezes_bought counts
  int lost = 0;           // an overall streak lost when the day lost_day - 1 ended, that can still be repaired
  int lost_day = -1;      // the day it can be repaired on
  int repair_month = -1;  // the month of the last repair (one a month)
};

// Away mode (features/away.cpp): food, quests and streaks pause from `from` to `until` (days, both included).
struct Away {
  int from = -1, until = -1; // -1 = not away
  int days_used = 0;         // of this year's balance::kAwayDaysPerYear
  int year = -1;             // the year days_used counts
};

// The weekly boss (features/boss.cpp). Its HP comes from the damage your habits did in the last few weeks.
struct Boss {
  int week = -1; // which week this boss belongs to
  int hp = 0;
  int max_hp = 0;
  int defeated = 0;
  int tier = 1;                                                // 1 .. balance::kBossMaxTier
  int damage = 0;                                              // all this week's damage, also after it was beaten
  int past_damage[balance::kBossWeeksAveraged] = {-1, -1, -1}; // the weeks before, newest first; -1 = none
};

// The weekly challenge (features/challenge.cpp). What it is comes from the week; this is what was done about it.
// Only for `week`: another week starts from nothing.
struct Challenge {
  int week = -1;
  int swap = -1;     // the challenge it was swapped for, -1 = the week's own
  bool done = false; // it has paid ...
  int done_day = -1; // ... on this day
};

// The featured stock (features/catalog.cpp): the entries picked for `week`, -1 = none. Picked once a week and saved,
// as what is still locked changes during the week.
struct Featured {
  int week = -1;
  int items[balance::kFeaturedItems] = {-1, -1, -1};
};
static_assert(balance::kFeaturedItems == 3, "Featured::items starts with one -1 per featured entry");

// ============================================================ Lifetime totals
// What the days no longer kept (balance::kKeepDays) added up to, so trophies can count everything ever done. The
// days still kept are added to these when they are needed (Game::totals()), so an undo changes the total exactly.
struct Totals {
  int glasses = 0, doses = 0, tasks = 0;
  int active_minutes = 0, activities = 0;
  int focus_rounds = 0, focus_minutes = 0;
  int perfect_days = 0;
  int times[kSourceCount] = {}; // each source's count (DayLog::earned)
};
constexpr int kTrophySlots = 96; // room for this many trophies

// ============================================================ The cat's room and what is owned
// The room on Home has a few spots, each holding at most one item, and a wall that can be papered. Everything is
// numbered by its place in kCatalog (features/catalog.cpp); the save writes keys, so the numbers can change.
// The spots are saved in this order: add new ones at the end.
enum class RoomSpot { WallLeft, WallRight, Floor, Rug };
constexpr int kRoomSpots = 4;
constexpr int kCatalogSlots = 128; // room for this many catalogue entries (one byte each)
constexpr int kWearSlots = 3;      // head, neck, face (WearSlot in game.hpp)

// The season track (features/seasons.cpp): the season it is for, the XP earned in it, and which item tiers gave their
// item (the others gave stars: it was owned already), so an undo takes back the right thing.
struct SeasonTrack {
  int id = -1;        // year * 6 + the season of the year; -1 = none yet
  int xp = 0;         // XP earned in the season
  uint32_t items = 0; // bits: tier n gave its item
};

struct Room {
  uint8_t owned[kCatalogSlots] = {};         // how many of each catalogue entry the user has
  int placed[kRoomSpots] = {-1, -1, -1, -1}; // the item in each spot, -1 = empty
  int wallpaper = -1;                        // the wallpaper up, -1 = the room's own wall
  int worn[kWearSlots] = {-1, -1, -1};       // what the cat wears on its head, neck and face, -1 = nothing
  int fur = -1;                              // the cat's coat, -1 = its own
  int scene = -1;                            // the room Home shows (a Scene entry), -1 = the first room
  int route[kActivityTypeSlots] = {-1, -1, -1, -1, -1, -1, -1, -1}; // each activity type's chosen route, -1 = none
  int gifts_waiting = 0;                                            // wrapped presents on the floor, not opened yet
  int gifts_opened = 0; // presents opened so far (picks what the next one holds)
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

// ============================================================ Learning the device
// A hint for each page, shown once. They are saved by number: only add new ones at the end.
enum class Hint : uint8_t { Home, Cat, Shop, WeighIn, Activity, Tasks, Focus, Alarm, Settings };
struct Guide {
  bool tutorial_done = false; // finished or skipped
  uint32_t hints_seen = 0;    // bits, by Hint
};

// ============================================================ Everything
struct State {
  Time adopted_at = 0;
  int last_day = 0; // the last game day tick() has seen
  std::map<int, DayLog, std::less<int>, DayAllocator<std::pair<const int, DayLog>>> days; // day number -> that day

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
  Wallet wallet;        // coins, stars and all the XP earned (game/economy.hpp)
  bool founder = false; // the game started again from a version 1 save: the cat is a founder's (save.cpp)
  int bond = 0;
  Streaks streaks;
  Boss boss;
  Challenge challenge;
  Featured featured;
  Totals lifetime;              // the days forgotten so far
  int trophy_day[kTrophySlots]; // the day each trophy was won, -1 = not yet (saved by key)
  State() { std::fill(trophy_day, trophy_day + kTrophySlots, -1); }
  Room room;
  Away away;
  bool pantry_started = false; // the starting kibble was given (a save from before the pantry gets it on loading)

  // Other
  Alarm alarm;
  Focus focus;
  Pomodoro pomodoro;
  TripKind trip_unread = TripKind::None;       // an expedition report Home shows until tapped
  int best_minutes[kActivityTypeSlots] = {};   // the longest session of each activity type (personal bests)
  uint32_t souvenirs[kActivityTypeSlots] = {}; // bits: the souvenirs found from each type's expedition
  Settings settings;
  SeasonTrack season;
  Guide guide;
};

} // namespace pet
