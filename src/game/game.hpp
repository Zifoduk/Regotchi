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
// Hungry: the pantry was empty at mealtime (features/pantry.cpp).
enum class Mood { Idle, Happy, Active, Sleep, Sad, Sick, Thirsty, Heavy, Unwell, Restless, Hungry };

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
  bool hungry = false; // the pantry was empty at mealtime (features/pantry.cpp)
  int meals_left = 0;  // kibble in the pantry
  int treats = 0;      // + mood today from meals and treats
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
  int tier = 0; // 0 easy, 1 medium, 2 hard (it pays a star)
};

// Trophies (features/trophies.cpp): 80, on 8 shelves.
enum class TrophyTier : uint8_t { Bronze, Silver, Gold, Platinum };
struct TrophyInfo {
  const char* key = "";
  const char* name = "";
  const char* how = ""; // how to win it
  TrophyTier tier = TrophyTier::Bronze;
  int shelf = 0;
  int need = 0; // what trophy_progress() counts up to
};
extern const int kTrophyCount;
extern const int kTrophyShelves;
TrophyInfo trophy_info(int trophy);
const char* trophy_shelf_name(int shelf); // "Water"
int find_trophy(const std::string& key);  // -1 if this firmware doesn't know it

// This week's challenge (features/challenge.cpp).
struct WeeklyChallenge {
  int kind = 0;
  std::string text;
  int progress = 0, goal = 0;
  bool done = false;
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

// ============================================================ The catalogue
// Everything that can be owned (Overhaul_plan.md, section 5.3). The price and the gate of each entry are in
// balance::kCatalogRules, at the same index. Owned entries are saved by key, so entries can be added anywhere;
// but keep the first 32 in place: older firmware reads them by number (the save's "room" line).
enum class Rarity { Common, Rare, Legendary };
enum class Kind {
  RoomItem,  // goes in a spot of the room
  Wallpaper, // the room's wall (Home's background)
  Founder,   // a room item only founders get (the game started again from an old save)
  Food,      // the pantry: eaten (Effect says what it does)
  Treat,     // used up for a small treat
  Boost,     // used up for a bonus all day; one a day
  Wearable,  // worn by the cat, in its WearSlot (drawn over the cat)
  Fur,       // the cat's coat colour (one at a time)
  Scene,     // a whole other room for Home (its background), one at a time; the room items come along
  Route,     // a second expedition for one activity type (features/focus.cpp), chosen instead of the first
};

// Where a wearable goes on the cat. Saved as a number: add new ones at the end.
enum class WearSlot { Head, Neck, Face };
bool is_consumable(Kind kind); // food, treats and boosts: bought again and again, used up

struct CatalogEntry {
  const char* key;  // saved by it, and its picture's name: "rug_round" -> sprite "item_rug_round"
  const char* name; // shown in the shop
  Kind kind;
  RoomSpot spot; // where a room item goes (only room items)
  Rarity rarity;
  int stack = 1;                  // how many can be held: 1 for things, more for consumables
  Effect effect = Effect::None;   // what using a consumable does (features/pantry.cpp)
  WearSlot wear = WearSlot::Head; // where a wearable goes
};
extern const CatalogEntry kCatalog[]; // features/catalog.cpp
extern const int kCatalogCount;
int find_catalog_entry(const std::string& key); // -1 if there is none
bool founders_only(int item);                   // never sold: only a founder's cat has it
int upgrade_base(int item); // the entry an upgrade needs owned first (Leafy plant -> Potted plant), -1 for none
const char* rarity_name(Rarity rarity);

// Names shown in the UI.
extern const char* const kActivityTypes[]; // "Walk", "Weights", ...
// Each activity type's expedition: what its checkpoints are and what it brings home (features/focus.cpp).
struct ExpeditionTheme {
  const char* journey;                                // "Nature walk"
  const char* verb;                                   // what a checkpoint is: "reached", "beaten", "unlocked"
  const char* checkpoints[balance::kMaxCheckpoints];  // "Park gate", ...
  const char* treasure;                               // "Hidden treasure"
  const char* extra;                                  // "Extra mile", "Bonus set", "Encore"
  const char* souvenirs[balance::kSouvenirsPerTheme]; // "Pine cone", ...
};
const ExpeditionTheme& expedition_theme(int type, int route = 0); // route 0: the first one; 1: the route bought
int route_type(int item);                     // the activity type a Route entry is for, -1 if it isn't a route
std::string souvenir_name(int type, int bit); // a souvenir by its bit in State::souvenirs (the route's come after)
const char* trait_name(Trait trait);          // "athletic"
int season_of_day(int day);            // 0..5: Snowfall (Jan-Feb), Blossom, Sunshine, Seaside, Harvest, Starlight
int season_id(int day);                // year * 6 + season_of_day: a new one every two months
const char* season_name(int season);   // "Snowfall"
const char* season_months(int season); // "January and February"
int season_item(int season, int n);    // the catalogue entry of a season's track item 0..2, or its rug (3)
std::string season_tier_reward(int season, int tier); // what a tier pays: "1 star", "Snow globe"...
const char* season_boss_name(int week);               // the season's boss in its last week, nullptr in other weeks
const char* season_boss_look(int week);
const char* trait_habit(Trait trait); // what makes it: "the activity goal met"

// What the exercise trip comes to next (Game::trail_next).
struct TrailNext {
  std::string name; // "Duck pond", "Hidden treasure", "Extra mile 2"
  int seconds = 0;  // of exercise until then
};
extern const int kActivityTypeCount;
const char* boss_name(int week);
const char* boss_look(int week);                 // the key of its pictures: boss_<look>, boss_<look>_hurt...
std::string format_challenge(int kind);          // "Move for 150 minutes"
std::string day_lines(int d, const DayLog& log); // a day as the save writes it (save.cpp)
int quest_tier(int kind);                        // 0 easy, 1 medium, 2 hard
int streak_chest_coins(int streak);              // what the chest of a streak's n-th day holds
const char* life_stage_name(LifeStage stage);
const char* quest_text(int kind); // "Drink 2 glasses before noon"
constexpr int kQuestSlots = 3;    // quests a day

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

  // ---- Learning the device (features/guide.cpp)
  void finish_tutorial();             // read to its end, or skipped
  bool hint_waiting(Hint hint) const; // not seen yet (none are until the tutorial is done)
  void see_hint(Hint hint);
  void restart_tutorial(); // show the tutorial and every hint again
  void set_volume(SoundGroup group, int percent);

  // ---- Saving (save.cpp)
  std::string serialize() const;
  bool deserialize(const std::string& text); // false if the text is broken or from an unknown version
  // The lines of the days forgotten since the last call (balance::kKeepDays), for the day archive on the card. Not
  // saved: a save from before they were forgotten still holds them, and forgets them again.
  std::string take_archived_days();
  // deserialize() read a save from before the fresh start (version 1): the game holds only its settings. The app
  // keeps that save as the backup, then calls begin() to adopt the new cat.
  bool started_over() const { return started_over_; }
  void begin(Time now);      // the cat arrives now (new_game() and a fresh start)
  static int save_version(); // the version serialize() writes, the newest deserialize() reads

  // ---- Water (features/water.cpp)
  void drink(Time now);
  bool undo_drink(Time now);                   // false if there was nothing to undo
  int water_combo(int day) const;              // the longest run of water reminders answered in time that day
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
  LifeStage life_stage_on(int day) const;
  int bond_level() const;

  // ---- Focus expedition (features/focus.cpp): runs while an activity is timed
  void focus_start(Time now);                   // an activity started
  void focus_abort(Time now);                   // the activity ended: the trip is over, its loot is kept
  void focus_discard(Time now);                 // the activity was thrown away: all the trip's loot goes too
  int focus_trip_seconds() const;               // the trip's length in exercise seconds (to the treasure)
  int checkpoint_count() const;                 // checkpoints before the treasure
  int checkpoint_seconds(int checkpoint) const; // exercise seconds into the trip where checkpoint 1.. is
  TrailNext trail_next(Time now) const;         // the next checkpoint, the treasure or the next extra mile
  int souvenirs_found(int type) const;          // on all of the type's expeditions
  int souvenirs_possible(int type) const;       // the first expedition's, and the route's once it is owned
  int route_chosen(int type) const;             // the Route entry trips of that type take, -1 = the first trip
  const ExpeditionTheme& trip_theme() const;    // this (or the last) exercise trip's

  // ---- Welcome back (features/welcome_back.cpp)
  int rested_days(int day) const;    // days before it without a check-in, up to balance::kRestedMaxDays
  int rested_xp_left(int day) const; // the bonus XP the day's habits can still add
  bool welcome_back(int day) const;  // enough rested days for the welcome-back quest

  // ---- Seasons (features/seasons.cpp)
  int season_tier() const;               // tiers of the track reached, 0..balance::kSeasonTiers
  int season_xp_in_tier() const;         // XP towards the next tier
  int season_of_item(int item) const;    // the season of the year an entry belongs to, -1 for none
  bool season_item_free(int item) const; // a season item gifts and boxes may hold (two seasons later)

  // ---- Personality (features/traits.cpp)
  int trait_days(Trait trait) const;      // days of the last balance::kTraitWindowDays with the trait's habit
  bool has_trait(Trait trait) const;      // enough of them
  Trait main_trait() const;               // the strongest one it has, Trait::None if none
  void focus_cancel();                    // quietly, no event
  int focus_seconds_left(Time now) const; // exercise still needed to bring the cat home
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
  // The alarm is ringing, snoozing, or due to ring within `lead` seconds (so its recording can be loaded first).
  bool alarm_near(Time now, Time lead) const;

  // ---- Reminders: quiet hours and ignored reminders (features/reminders.cpp)
  bool quiet_hours(Time now) const; // 22:00 -> 09:00: no reminders, no sound but the alarm
  Ignored ignored(Time now) const;

  // ---- The economy: the wallet and levels (features/economy.cpp); the weekly boss (features/boss.cpp)
  int level() const;             // from all the XP earned (Wallet::xp_total)
  int xp_in_level() const;       // XP into the current level
  int xp_for_next_level() const; // XP the current level needs in all

  // ---- The catalogue: the shop, the room, mystery gifts (features/catalog.cpp). An item is a catalogue entry's
  // number (its place in kCatalog).
  bool buy_item(int item, Time now); // false if it is locked, not sold, already owned or too dear
  void undo_buy(int item, Time now); // gives the coins and stars back
  void place_item(int item);         // put an owned item in its spot (or a wallpaper up), or take it away again
  void open_gift(Time now);          // unwrap a waiting present: a catalogue entry not owned yet
  bool owns_item(int item) const;
  bool item_unlocked(int item) const;   // in the shop: sold, and its gate is met
  bool item_featured(int item) const;   // this week's featured stock, still locked: it can be bought anyway
  bool item_buyable(int item) const;    // unlocked or featured (only buying skips the gate: gifts don't)
  Price item_price(int item) const;     // nothing = never sold
  int item_level(int item) const;       // the level its gate needs
  Missing item_missing(int item) const; // the first part of its gate not met yet
  bool can_afford(Price price) const;
  int owned_count(int item) const;      // how many are held (consumables can be more than 1)
  int placed_item(RoomSpot spot) const; // -1 = empty
  int wallpaper() const;                // -1 = the room's own wall
  int worn(WearSlot slot) const;        // the wearable the cat has on there, -1 = none
  int fur() const;                      // the cat's coat (a Fur entry), -1 = its own
  int scene() const;                    // the room Home shows (a Scene entry), -1 = the cat's first room
  bool item_in_use(int item) const;     // placed in the room, the wallpaper up, worn, or the cat's coat
  int next_unlock() const;              // the next entry a level-up puts in the shop, -1 if none are left

  // ---- The pantry: food, treats and boosts (features/pantry.cpp)
  bool use_item(int item, Time now); // eat, give a treat or start a boost; false if it can't be used now
  void undo_use(int item, Time now); // kibble, fish dinners and treats: a feast or a boost can't be taken back
  std::string why_not_use(int item, Time now) const; // "" if use_item() would work, else why not (for the UI)
  int meals_left() const;                            // kibble in the pantry
  bool hungry(Time now) const;                       // the pantry was empty at mealtime and the cat hasn't eaten today
  bool fed_today(Time now) const;
  Effect boost_today(Time now) const; // Effect::None if no boost was used today

  // ---- Shop extras: streak freezes, rerolls, streak repair, mystery boxes (features/shop_extras.cpp)
  int freeze_price(Time now) const; // 0 = none for sale (2 held, or this month's 3 are bought)
  bool buy_freeze(Time now);
  void undo_buy_freeze(Time now);
  int reroll_price(Time now) const; // 0 = no reroll left today
  bool reroll_quest(int slot, Time now);
  void undo_reroll(int slot, Time now);
  int repair_price(Time now) const; // stars; 0 = nothing to repair now
  bool repair_streak(Time now);
  void undo_repair(Time now);
  bool box_for_sale() const;              // false once the box's pool is empty
  int buy_box(bool with_stars, Time now); // the entry it held, -1 if it couldn't be bought

  // ---- Away mode (features/away.cpp): food, quests and streaks pause
  bool away(int day) const;
  int away_days_left(Time now) const;  // of this year's balance::kAwayDaysPerYear
  bool start_away(int days, Time now); // from today, for this many days (today counts)
  void end_away(Time now);             // back early: the days not used yet are given back

  // ---- Trophies (features/trophies.cpp)
  bool trophy_won(int trophy) const;
  int trophies_won() const;
  int trophy_progress(int trophy, Time now) const;       // up to trophy_info(trophy).need
  Totals totals() const;                                 // everything ever done (the lifetime totals and the days kept)
  bool doses_on_time(int day, int window_minutes) const; // every dose within this of its time (and there is one)

  // ---- The weekly challenge (features/challenge.cpp)
  WeeklyChallenge challenge(Time now) const;
  int challenge_reroll_price(Time now) const; // 0 = no swap now (one a week, not once done)
  bool reroll_challenge(Time now);
  void undo_reroll_challenge(Time now);

  // ---- Unlocks (features/unlocks.cpp)
  Missing check(const Requirement& need) const; // the first thing missing, or Gate::None

  // ---- Daily goals, quests and streaks (features/goals.cpp)
  std::vector<Quest> quests(Time now) const;
  int streak_chest_tonight(Time now) const; // the coins tonight's streak chest holds if today counts, else 0
  int daily_goals_met(int day) const;       // 0..4: water, vitamins, activity, tasks
  // The daily ceremonies: which one belongs to this time of day, and what they show.
  Ceremony ceremony(Time now) const;
  // True in the evening recap's part of the day: the wrap-up's (or the Sunday report card's), 21:00 to 04:00.
  bool recap_time(Time now) const;
  DaySummary day_summary(int day) const;
  WeekReport week_report(int day) const; // the week that `day` is in, from its Monday up to `day`

 private:
  struct LastReroll {
    int day = -1, slot = -1, before = -1; // what undo_reroll() puts back (not saved: an undo is straight after)
  };
  LastReroll last_reroll_;
  std::vector<Event> events_;
  bool started_over_ = false;
  std::string archived_days_; // take_archived_days()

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
  void bring_home_souvenir(); // features/focus.cpp: the treasure's souvenir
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

  // features/economy.cpp. A feature calls earn() when something pays and unearn() when it is undone: the source's
  // line in balance::kSources says what it pays (count times, within its daily cap). A source whose amount varies
  // (activity, Perfect Day...) passes the amount instead; its undo passes the same amount back.
  Payout earn(Source source, int day, int count = 1);
  Payout earn(Source source, int day, Payout amount);
  Payout unearn(Source source, int day, int count = 1);
  Payout unearn(Source source, int day, Payout amount);
  // Into the wallet, the boss and the day's counts; `boost` adds the day's boosts (not to an amount already paid).
  Payout pay(Source source, int day, Payout payout, int times, bool boost = true);
  // features/boss.cpp
  void damage_boss(int day, int damage);
  void update_weekly_boss(int day);
  void heal_boss(int day);
  int boss_hp() const;
  Payout boss_reward() const;
  // features/challenge.cpp
  std::vector<int> challenge_order(int week) const;
  int challenge_kind(int week) const;
  int challenge_progress(int kind, int day) const;
  void check_challenge(int day);
  void recheck_challenge(int day);
  void open_streak_chest(int day);           // features/goals.cpp
  Payout on_time_bonus(Source source) const; // features/economy.cpp
  // features/trophies.cpp
  void archive_day(const DayLog& log);
  void check_trophies(int day);
  void recheck_trophies(int day);
  int last_trophy_check_ = -1; // the minute tick() last checked the trophies (not saved)

  // features/shop_extras.cpp
  int next_quest(int day, int slot) const;                         // the quest a reroll brings, -1 if none
  std::vector<int> box_pool(Rarity wanted, bool any_rarity) const; // what a mystery box can hold
  // features/pantry.cpp
  void start_pantry();                                         // the starting kibble, once
  void tick_meals(Time now);                                   // the day's meal from the pantry
  Payout boosted(int day, Source source, Payout payout) const; // with the day's feast and boost
  int rested_bonus(int day, int xp);    // features/welcome_back.cpp: the rested XP a habit's xp adds (or takes back)
  void advance_season(int day, int xp); // features/seasons.cpp: XP on the track, paying (or taking back) tiers
  void give_season_tier(int day, int tier);
  void take_season_tier(int day, int tier);
  void tick_season(Time now);
  // features/catalog.cpp
  void find_gift(int day, uint32_t seed, int chance_percent); // maybe a present (daily limit)
  bool free_pick(int item) const;                             // gifts and loot may hold it (not owned, not gated)
  void pick_featured(int day);                                // a new week's featured stock
  int pick_unowned_item(uint32_t seed, Rarity wanted) const;  // a free_pick() of that rarity; -1 if none
  bool anything_to_find() const;                              // an entry not owned is left, whatever its gate
  void give_item(int item);                                   // own it, and put it up if its place is empty
  void take_back_item(int item); // undoes give_item(): one less, its place emptied if it was up
  void give_founder_items();     // a founder's cat starts with these
  void announce_unlocks(int level);
  void drop_boss_loot(int week, int tier);

  // features/goals.cpp
  void check_goals(Time now);
  void recheck_goals(int day); // after an undo: takes back quests and Perfect Day that no longer hold
  void close_day(int day);
  bool is_perfect_day(int day) const;
  std::vector<int> quest_kinds(int day) const;           // today's three, rerolls included
  std::vector<int> quest_order(int day, int tier) const; // every kind in the day's order (rerolls take the next ones)
  bool quest_kind_done(int kind, int day) const;
  bool quest_is_done(int kind, int day) const;
};

} // namespace pet
