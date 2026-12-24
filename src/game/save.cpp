// Saving and loading the game as text.
//
// The format is one record per line: a key word, then its values separated by spaces,
// for example "goals 8 30". Free text (names, titles) is always the last thing on its line.
// It is plain text so you can open sim_save.txt and read or edit it while testing.
//
// Adding a new saved field: write it at the END of an existing line (or on a new line
// with a new key), and when reading, cope with old saves that don't have it yet
// (see activity_xp on the "day" line below). Old saves on your device must keep loading.
//
// Changing what an existing value means, or removing one, is the only time to raise kSaveVersion. Then add a
// step to upgrade() that turns a save of the version before into the new one, and keep a save of the new
// version in tests/saves/ (see Documentation/Code/Game.md, "Changing the meaning of a saved value").
//
// Version 2 started the game again (Documentation/Economy/Overhaul_plan.md, section 8): a version 1 save is read
// only for the device's settings (fresh_start_from() below), and the app keeps it as the backup.
//
// The key "stored" is taken: src/save_store.hpp ends each stored save with "stored N" to tell the newest copy.
// Reading skips it, as it skips every key it doesn't know.
#include <algorithm>
#include <cstdio>
#include <sstream>

#include "game/game.hpp"

namespace pet {

// The version written into new saves, and the oldest one this firmware can still read and upgrade.
static constexpr int kSaveVersion = 2;
static constexpr int kOldestSaveVersion = 1;
static constexpr int kFreshStartVersion = 2; // a save older than this keeps only its settings

// The new game a save from before the fresh start turns into: a new cat, no history, and none of the old economy,
// but the device set up as it was. The cat is a founder's (it came from the first version of the game).
static State fresh_start_from(const State& old) {
  State s;
  s.water_goal = old.water_goal;
  s.activity_goal = old.activity_goal;
  s.vitamins = old.vitamins;
  s.weigh_in_minute = old.weigh_in_minute;
  s.activity_minute = old.activity_minute;
  s.plan.mode = PlanMode::Pace; // the plan starts again with the weights; only its pace is a setting
  s.plan.pace = old.plan.pace;
  s.last_activity_type = old.last_activity_type;
  s.alarm.enabled = old.alarm.enabled;
  s.alarm.minute = old.alarm.minute;
  s.alarm.days_mask = old.alarm.days_mask;
  const Pomodoro& p = old.pomodoro;
  s.pomodoro.focus_minutes = p.focus_minutes;
  s.pomodoro.break_minutes = p.break_minutes;
  s.pomodoro.long_break_minutes = p.long_break_minutes;
  s.pomodoro.long_break_every = p.long_break_every;
  s.pomodoro.rounds = p.rounds;
  s.settings = old.settings; // sound, volumes, brightness, the expedition's length, screen turning
  s.founder = true;
  return s;
}

// [1, 2, 3] -> "1,2,3"; an empty list -> "-"
template <class List> static std::string join(const List& v) {
  if (v.empty()) return "-";
  std::string s;
  for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + std::to_string(v[i]);
  return s;
}

// "1,2,3" -> [1, 2, 3]; "-" -> an empty list
static std::vector<int> split(const std::string& s) {
  std::vector<int> v;
  if (s == "-") return v;
  std::stringstream ss(s);
  std::string item;
  while (std::getline(ss, item, ',')) v.push_back(std::stoi(item));
  return v;
}

// Everything left on the line, without the leading spaces (for names and titles).
// An expedition report on one line. New values go at the end (and are optional when read).
static void write_trip(std::ostream& o, const char* key, const TripReport& r) {
  o << key << " " << r.minutes << " " << r.rounds << " " << r.tasks << " " << r.skips << " " << r.failed << " " << r.xp
    << " " << r.coins << " " << r.damage << " " << r.lost_xp << " " << r.lost_coins << " " << r.checkpoints << " "
    << r.treasure << " " << r.extra_miles << " " << r.souvenir << " " << r.best << "\n";
}

static void read_trip(std::istringstream& in, TripReport& r) {
  in >> r.minutes >> r.rounds >> r.tasks >> r.skips >> r.failed >> r.xp >> r.coins >> r.damage >> r.lost_xp >>
      r.lost_coins;
  if (!(in >> r.checkpoints)) in.clear();                                       // older saves: no trail
  if (!(in >> r.treasure >> r.extra_miles >> r.souvenir >> r.best)) in.clear(); // older saves: no themes
}

static std::string rest_of(std::istringstream& in) {
  std::string r;
  std::getline(in, r);
  in.clear(); // an empty remainder is not an error
  size_t p = r.find_first_not_of(' ');
  return p == std::string::npos ? "" : r.substr(p);
}

// Brings a save written as `version` up to date, one version at a time, so a device that skipped several firmware
// updates still keeps its history. deserialize() has already read the values as they were written; each step
// changes what they mean into what the next version expects. A step for version v turns it into v + 1,
// for example:
//
//   case 1:  // version 2 counts the boss's HP in tenths
//     s.boss.hp *= 10;
//     s.boss.max_hp *= 10;
//     break;
static void upgrade(State& s, int version) {
  for (int v = version; v < kSaveVersion; v++) {
    switch (v) {
    default:
      (void)s; // no steps yet: version 1 is the only one so far
      break;
    }
  }
}

// A day's lines in the save: "day D ...", and "earned D ..." if a source paid that day. The day archive on the card
// (PET/DAYS.TXT, app/save_store.hpp) holds the same lines for the days no longer kept.
static void write_day(std::ostream& o, int d, const DayLog& l) {
  o << "day " << d << " " << l.active_minutes << " " << l.activities << " " << l.first_activity_minute << " "
    << l.tasks_done << " " << l.pets << " " << l.coins << " " << l.quests_done << " " << l.vit_reminded << " "
    << l.perfect << " " << l.weighed << " " << l.checked_in << " " << l.weigh_reminded << " " << l.goals_closed << " "
    << join(l.glass_minutes) << " " << join(l.vit_minutes) << " " << l.activity_xp << " " << l.water_reminded << " "
    << l.activity_reminded << " " << l.gifts_found << " " << l.pomodoro_rounds << " " << l.pomodoro_minutes << " "
    << l.perfect_coins << " " << l.habit_coins << " " << l.fed << " " << l.hungry << " " << (int)l.special_meal << " "
    << (int)l.boost << " " << l.mood_bonus << " " << l.rerolls << " " << l.quest_swap[0] << " " << l.quest_swap[1]
    << " " << l.quest_swap[2] << " " << l.vit_on_time << " " << l.rested_xp_base << "\n";
  // What each source paid that day, by name: "earned 20456 glass 8 8 task 3 9" (times, coins).
  std::string earned;
  for (int i = 0; i < kSourceCount; i++)
    if (l.earned.times[i] || l.earned.coins[i])
      earned += std::string(" ") + balance::kSources[i].key + " " + std::to_string(l.earned.times[i]) + " " +
                std::to_string(l.earned.coins[i]);
  if (!earned.empty()) o << "earned " << d << earned << "\n";
}

std::string day_lines(int d, const DayLog& log) {
  std::ostringstream o;
  write_day(o, d, log);
  return o.str();
}

std::string Game::serialize() const {
  std::ostringstream o;
  const State& s = state;
  o << "version " << kSaveVersion << "\n";
  o << "adopted " << s.adopted_at << "\n";
  o << "last_day " << s.last_day << "\n";
  o << "goals " << s.water_goal << " " << s.activity_goal << "\n";
  o << "reminders " << s.weigh_in_minute << " " << s.activity_minute << "\n";
  // The XP is saved as the level and the XP into it, as before the wallet kept all the XP (so older firmware reads it).
  int level = level_for_xp(s.wallet.xp_total);
  o << "progress " << s.wallet.xp_total - xp_to_reach(level) << " " << level << " " << s.wallet.coins << " " << s.bond
    << "\n";
  o << "stars " << s.wallet.stars << "\n";
  o << "founder " << s.founder << "\n";
  const Streaks& k = s.streaks;
  o << "streaks " << k.water << " " << k.vitamins << " " << k.activity << " " << k.tasks << " " << k.overall << " "
    << k.best_overall << " " << k.freezes << " " << k.freezes_bought << " " << k.freeze_month << " " << k.lost << " "
    << k.lost_day << " " << k.repair_month << "\n";
  o << "pantry " << s.pantry_started << "\n";
  o << "away " << s.away.from << " " << s.away.until << " " << s.away.days_used << " " << s.away.year << "\n";
  char buf[160];
  std::snprintf(buf, sizeof buf, "body %.2f %.2f %.2f %d %d %d\n", s.start_kg, s.goal_kg, s.best_avg, s.shown_stage,
                s.stage_step_day, s.milestones);
  o << buf;
  for (const WeightEntry& w : s.weights) {
    std::snprintf(buf, sizeof buf, "weight %d %.2f\n", w.day, w.kg);
    o << buf;
  }
  for (const Vitamin& v : s.vitamins) o << "vitamin " << v.minute << " " << v.name << "\n";
  o << "next_task " << s.next_task_id << "\n";
  for (const Task& t : s.tasks)
    o << "task " << t.id << " " << t.day << " " << t.due_minute << " " << t.done_day << " " << t.reminded << " "
      << t.title << "\n";
  for (const Task& t : s.tasks)
    if (t.on_time) o << "task_on_time " << t.id << "\n";
  const Alarm& a = s.alarm;
  o << "alarm " << a.enabled << " " << a.minute << " " << (int)a.days_mask << " " << a.snooze_until << " " << a.rang_at
    << " " << a.last_fired_day << " " << a.ringing << "\n";
  const Pomodoro& pomodoro = s.pomodoro;
  o << "pomodoro_settings " << pomodoro.focus_minutes << " " << pomodoro.break_minutes << " "
    << pomodoro.long_break_minutes << " " << pomodoro.long_break_every << " " << pomodoro.rounds << "\n";
  o << "pomodoro " << (int)pomodoro.phase << " " << pomodoro.round << " " << pomodoro.phase_start << " "
    << pomodoro.phase_end << " " << pomodoro.paused_at << " " << pomodoro.session_rounds << " "
    << pomodoro.check_in_round << "\n";
  for (const PomodoroTask& t : pomodoro.tasks) o << "pomodoro_task " << t.task_id << " " << t.round << "\n";
  for (int id : pomodoro.bonus_task_ids) o << "pomodoro_bonus_task " << id << "\n";
  o << "focus " << s.focus.active << " " << s.focus.start << " " << s.focus.end << " " << s.focus.completed << "\n";
  write_trip(o, "trip_exercise", s.focus.report);
  write_trip(o, "trip_focus", pomodoro.report);
  o << "trip_unread " << (int)s.trip_unread << "\n";
  o << "focus_type " << s.focus.type << " " << s.focus.route << "\n";
  o << "season " << s.season.id << " " << s.season.xp << " " << s.season.items << "\n";
  o << "best_minutes";
  for (int minutes : s.best_minutes) o << " " << minutes;
  o << "\n";
  o << "souvenirs";
  for (uint32_t found : s.souvenirs) o << " " << found;
  o << "\n";
  std::snprintf(buf, sizeof buf, "plan %d %.2f %d %d %.2f\n", (int)s.plan.mode, s.plan.pace, s.plan.target_day,
                s.plan.start_day, s.plan.start_kg);
  o << buf;
  const ActivitySession& a2 = s.activity;
  o << "activity " << a2.active << " " << a2.type << " " << a2.start << " " << a2.paused_at << " " << a2.paused_total
    << " " << s.last_activity_type << "\n";
  o << "settings " << s.settings.sound << " " << s.settings.brightness << " " << s.settings.focus_minutes << " "
    << s.settings.turn_screen << "\n";
  o << "guide " << s.guide.tutorial_done << " " << s.guide.hints_seen << "\n";
  const int* vol = s.settings.volume;
  o << "volume " << vol[kSoundAlarm] << " " << vol[kSoundTouch] << " " << vol[kSoundMisc] << " " << vol[kSoundReminder]
    << "\n";
  const Boss& b = s.boss;
  o << "boss " << b.week << " " << b.hp << " " << b.max_hp << " " << b.defeated << " " << b.tier << " " << b.damage;
  for (int damage : b.past_damage) o << " " << damage;
  o << "\n";
  const Challenge& c = s.challenge;
  o << "challenge " << c.week << " " << c.swap << " " << c.done << " " << c.done_day << "\n";
  // "featured 2971 lamp_brass bookshelf cap_red": the week, then its entries by key (older saves have none)
  if (s.featured.week >= 0) {
    o << "featured " << s.featured.week;
    for (int item : s.featured.items)
      if (item >= 0) o << " " << kCatalog[item].key;
    o << "\n";
  }
  // The lifetime totals of the days forgotten, then each source's count by name (like the "earned" lines).
  const Totals& t = s.lifetime;
  o << "lifetime " << t.glasses << " " << t.doses << " " << t.tasks << " " << t.active_minutes << " " << t.activities
    << " " << t.focus_rounds << " " << t.focus_minutes << " " << t.perfect_days;
  for (int i = 0; i < kSourceCount; i++)
    if (t.times[i]) o << " " << balance::kSources[i].key << " " << t.times[i];
  o << "\n";
  for (int i = 0; i < kTrophyCount; i++)
    if (s.trophy_day[i] >= 0) o << "trophy " << trophy_info(i).key << " " << s.trophy_day[i] << "\n";
  const Room& r = s.room;
  // The "room" line is for older firmware (an update rolled back): the first 32 entries as bits, the spots by number.
  // This firmware reads the own/place/wallpaper lines, by key.
  uint32_t first_bits = 0;
  for (int i = 0; i < std::min(kCatalogCount, 32); i++)
    if (r.owned[i]) first_bits |= 1u << i;
  o << "room " << first_bits;
  for (int spot : r.placed) o << " " << spot;
  o << "\n";
  o << "gifts " << r.gifts_waiting << " " << r.gifts_opened << "\n";
  for (int i = 0; i < kCatalogCount; i++)
    if (r.owned[i]) o << "own " << kCatalog[i].key << " " << (int)r.owned[i] << "\n";
  for (int spot = 0; spot < kRoomSpots; spot++)
    if (r.placed[spot] >= 0) o << "place " << spot << " " << kCatalog[r.placed[spot]].key << "\n";
  if (r.wallpaper >= 0) o << "wallpaper " << kCatalog[r.wallpaper].key << "\n";
  for (int slot = 0; slot < kWearSlots; slot++)
    if (r.worn[slot] >= 0) o << "wear " << slot << " " << kCatalog[r.worn[slot]].key << "\n";
  if (r.fur >= 0) o << "fur " << kCatalog[r.fur].key << "\n";
  if (r.scene >= 0) o << "scene " << kCatalog[r.scene].key << "\n";
  for (int type = 0; type < kActivityTypeSlots; type++)
    if (r.route[type] >= 0) o << "route " << type << " " << kCatalog[r.route[type]].key << "\n";
  for (const auto& [d, l] : s.days) write_day(o, d, l);
  return o.str();
}

std::string Game::take_archived_days() {
  std::string lines;
  lines.swap(archived_days_);
  return lines;
}

int Game::save_version() {
  return kSaveVersion;
}

// Reads into a fresh State and only replaces the real one if everything went well,
// so a broken save never leaves the game half-loaded.
bool Game::deserialize(const std::string& text) {
  State s;
  s.guide = {true, ~0u}; // older saves have no guide line: whoever plays them knows the device already
  int version = 0;       // 0 until the "version" line is read
  // The "room" line, for a save from before the catalogue was saved by key (its first 32 entries, by number).
  uint32_t room_bits = 0;
  int room_spots[kRoomSpots] = {-1, -1, -1, -1};
  bool by_key = false; // the save has "own" or "place" lines: they win over the "room" line
  try {
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
      if (line.empty()) continue;
      std::istringstream in(line);
      std::string key;
      in >> key;
      if (key == "version") {
        in >> version;
        // A save from newer firmware can't be read safely: its values may mean something else.
        if (version < kOldestSaveVersion || version > kSaveVersion) return false;
      } else if (key == "adopted")
        in >> s.adopted_at;
      else if (key == "last_day")
        in >> s.last_day;
      else if (key == "goals")
        in >> s.water_goal >> s.activity_goal;
      else if (key == "reminders") // older saves have no reminders line: the State defaults stay
        in >> s.weigh_in_minute >> s.activity_minute;
      else if (key == "progress") {
        int xp = 0, level = 1;
        in >> xp >> level >> s.wallet.coins >> s.bond;
        s.wallet.xp_total = xp_to_reach(std::max(1, level)) + xp;
      } else if (key == "stars") // older saves have none
        in >> s.wallet.stars;
      else if (key == "founder")
        in >> s.founder;
      else if (key == "streaks") {
        Streaks& k = s.streaks;
        in >> k.water >> k.vitamins >> k.activity >> k.tasks >> k.overall >> k.best_overall >> k.freezes;
        // Older saves: nothing bought, nothing to repair.
        if (!in.fail() && !(in >> k.freezes_bought >> k.freeze_month >> k.lost >> k.lost_day >> k.repair_month))
          in.clear();
      } else if (key == "pantry")
        in >> s.pantry_started;
      else if (key == "away") // older saves: never away
        in >> s.away.from >> s.away.until >> s.away.days_used >> s.away.year;
      else if (key == "body")
        in >> s.start_kg >> s.goal_kg >> s.best_avg >> s.shown_stage >> s.stage_step_day >> s.milestones;
      else if (key == "weight") {
        WeightEntry w;
        in >> w.day >> w.kg;
        s.weights.push_back(w);
      } else if (key == "vitamin") {
        Vitamin v;
        in >> v.minute;
        v.name = rest_of(in);
        s.vitamins.push_back(v);
      } else if (key == "next_task")
        in >> s.next_task_id;
      else if (key == "task") {
        Task t;
        in >> t.id >> t.day >> t.due_minute >> t.done_day >> t.reminded;
        t.title = rest_of(in);
        s.tasks.push_back(t);
      } else if (key == "alarm") {
        Alarm& a = s.alarm;
        int mask = 0;
        in >> a.enabled >> a.minute >> mask >> a.snooze_until >> a.rang_at >> a.last_fired_day >> a.ringing;
        a.days_mask = (uint8_t)mask;
      } else if (key == "pomodoro_settings") { // older saves have no pomodoro lines: the defaults stay
        Pomodoro& p = s.pomodoro;
        in >> p.focus_minutes >> p.break_minutes >> p.long_break_minutes >> p.long_break_every >> p.rounds;
      } else if (key == "pomodoro") {
        int phase = 0;
        in >> phase >> s.pomodoro.round >> s.pomodoro.phase_start >> s.pomodoro.phase_end >> s.pomodoro.paused_at;
        if (!(in >> s.pomodoro.session_rounds)) { // older saves: the session runs to the Rounds setting
          in.clear();
          s.pomodoro.session_rounds = s.pomodoro.rounds;
        }
        if (!(in >> s.pomodoro.check_in_round)) in.clear(); // older saves: no expedition bonuses
        s.pomodoro.phase = phase == 1 ? PomodoroPhase::Focus : phase == 2 ? PomodoroPhase::Break : PomodoroPhase::Off;
      } else if (key == "pomodoro_bonus_task") {
        int id = 0;
        if (in >> id) s.pomodoro.bonus_task_ids.push_back(id);
      } else if (key == "trip_exercise") {
        read_trip(in, s.focus.report);
      } else if (key == "trip_focus") {
        read_trip(in, s.pomodoro.report);
      } else if (key == "season") { // "season 12157 4200 1": the season, its XP, the item tiers that gave items
        in >> s.season.id >> s.season.xp >> s.season.items;
      } else if (key == "focus_type") {
        in >> s.focus.type;
        if (!(in >> s.focus.route)) { // older saves: the first expedition
          s.focus.route = 0;
          in.clear();
        }
      } else if (key == "best_minutes") { // as many as were saved: older saves had fewer types
        for (int& minutes : s.best_minutes)
          if (!(in >> minutes)) break;
      } else if (key == "souvenirs") {
        for (uint32_t& found : s.souvenirs)
          if (!(in >> found)) break;
      } else if (key == "trip_unread") {
        int kind = 0;
        in >> kind;
        s.trip_unread = kind == 1 ? TripKind::Exercise : kind == 2 ? TripKind::Focus : TripKind::None;
      } else if (key == "pomodoro_task") {
        PomodoroTask t;
        in >> t.task_id >> t.round;
        s.pomodoro.tasks.push_back(t);
      } else if (key == "focus")
        in >> s.focus.active >> s.focus.start >> s.focus.end >> s.focus.completed;
      else if (key == "plan") {
        int mode = 0;
        in >> mode >> s.plan.pace >> s.plan.target_day >> s.plan.start_day >> s.plan.start_kg;
        s.plan.mode = mode ? PlanMode::TargetDate : PlanMode::Pace;
      } else if (key == "activity") {
        ActivitySession& a = s.activity;
        in >> a.active >> a.type >> a.start >> a.paused_at >> a.paused_total >> s.last_activity_type;
      } else if (key == "settings") {
        in >> s.settings.sound >> s.settings.brightness >> s.settings.focus_minutes;
        if (!in.fail() && !(in >> s.settings.turn_screen)) in.clear(); // older saves: turning stays on
      } else if (key == "guide") {
        in >> s.guide.tutorial_done >> s.guide.hints_seen;
      } else if (key == "volume") {
        in >> s.settings.volume[kSoundAlarm] >> s.settings.volume[kSoundTouch] >> s.settings.volume[kSoundMisc];
        if (!in.fail() && !(in >> s.settings.volume[kSoundReminder])) in.clear(); // older saves: no reminder volume
      } else if (key == "boss") {
        Boss& b = s.boss;
        in >> b.week >> b.hp >> b.max_hp >> b.defeated;
        if (!(in >> b.tier >> b.damage)) in.clear(); // older saves: tier 1, and no past weeks (the least HP)
        for (int& damage : b.past_damage)
          if (!(in >> damage)) in.clear(), damage = -1;
        b.tier = std::clamp(b.tier, 1, balance::kBossMaxTier);
      } else if (key == "lifetime") {
        Totals& t = s.lifetime;
        in >> t.glasses >> t.doses >> t.tasks >> t.active_minutes >> t.activities >> t.focus_rounds >>
            t.focus_minutes >> t.perfect_days;
        std::string name;
        int count = 0;
        while (in >> name >> count) // a source this firmware doesn't know is skipped
          for (int i = 0; i < kSourceCount; i++)
            if (name == balance::kSources[i].key) t.times[i] = count;
        in.clear();
      } else if (key == "trophy") { // "trophy first_sip 20456": a trophy this firmware doesn't know is skipped
        std::string name;
        int won = -1;
        in >> name >> won;
        int trophy = find_trophy(name);
        if (trophy >= 0) s.trophy_day[trophy] = won;
      } else if (key == "challenge") {
        Challenge& c = s.challenge;
        in >> c.week >> c.swap >> c.done >> c.done_day;
      } else if (key == "featured") { // a key this firmware doesn't know is skipped
        Featured& f = s.featured;
        in >> f.week;
        std::string name;
        for (int slot = 0; slot < balance::kFeaturedItems && in >> name;) {
          int item = find_catalog_entry(name);
          if (item >= 0) f.items[slot++] = item;
        }
      } else if (key == "task_on_time") { // after the task lines
        int id = 0;
        in >> id;
        for (Task& t : s.tasks)
          if (t.id == id) t.on_time = true;
      } else if (key == "room") { // older saves have no room or gifts lines: the room starts empty
        in >> room_bits;          // used only if there are no "own" lines (a save from before them)
        for (int& spot : room_spots) in >> spot;
      } else if (key == "own") { // "own rug_round 1": a key this firmware doesn't know is skipped
        std::string name;
        int count = 0;
        in >> name >> count;
        int item = find_catalog_entry(name);
        if (item >= 0) s.room.owned[item] = (uint8_t)std::clamp(count, 0, kCatalog[item].stack);
        by_key = true;
      } else if (key == "place") { // "place 2 plant": spot, item
        int spot = -1;
        std::string name;
        in >> spot >> name;
        if (spot >= 0 && spot < kRoomSpots) s.room.placed[spot] = find_catalog_entry(name);
        by_key = true;
      } else if (key == "wear") { // "wear 1 wear_collar": slot, item
        int slot = -1;
        std::string name;
        in >> slot >> name;
        if (slot >= 0 && slot < kWearSlots) s.room.worn[slot] = find_catalog_entry(name);
      } else if (key == "fur") {
        std::string name;
        in >> name;
        s.room.fur = find_catalog_entry(name);
      } else if (key == "scene") {
        std::string name;
        in >> name;
        s.room.scene = find_catalog_entry(name);
      } else if (key == "route") { // "route 0 route_beach": activity type, item
        int type = -1;
        std::string name;
        in >> type >> name;
        if (type >= 0 && type < kActivityTypeSlots) s.room.route[type] = find_catalog_entry(name);
      } else if (key == "wallpaper") {
        std::string name;
        in >> name;
        s.room.wallpaper = find_catalog_entry(name);
      } else if (key == "gifts")
        in >> s.room.gifts_waiting >> s.room.gifts_opened;
      else if (key == "day") {
        int d = 0;
        DayLog l;
        std::string glasses, vits;
        in >> d >> l.active_minutes >> l.activities >> l.first_activity_minute >> l.tasks_done >> l.pets >> l.coins >>
            l.quests_done >> l.vit_reminded >> l.perfect >> l.weighed >> l.checked_in >> l.weigh_reminded >>
            l.goals_closed >> glasses >> vits;
        // Older saves have no activity_xp, or no reminder flags after it.
        if (!(in >> l.activity_xp >> l.water_reminded >> l.activity_reminded)) in.clear();
        if (!(in >> l.gifts_found)) in.clear();                           // older saves: no gifts found
        if (!(in >> l.pomodoro_rounds >> l.pomodoro_minutes)) in.clear(); // older saves: no focus sessions
        if (!(in >> l.perfect_coins)) in.clear(); // older saves: their Perfect Days can't be taken back
        if (!(in >> l.habit_coins)) in.clear();   // older saves: no soft cap
        int meal = 0, boost = 0;                  // older saves: no pantry, no rerolls
        if (in >> l.fed >> l.hungry >> meal >> boost >> l.mood_bonus >> l.rerolls >> l.quest_swap[0] >>
            l.quest_swap[1] >> l.quest_swap[2]) {
          l.special_meal = (Effect)meal;
          l.boost = (Effect)boost;
        } else
          in.clear();
        if (!(in >> l.vit_on_time)) in.clear();    // older saves: no on-time bonuses to take back
        if (!(in >> l.rested_xp_base)) in.clear(); // older saves: no rested bonus paid
        std::vector<int> glass_list = split(glasses), vit_list = split(vits);
        l.glass_minutes.assign(glass_list.begin(), glass_list.end());
        l.vit_minutes.assign(vit_list.begin(), vit_list.end());
        s.days[d] = l;
      } else if (key == "earned") { // after its day's line; older saves have none
        int d = 0;
        in >> d;
        DayEarnings& earned = s.days[d].earned;
        std::string name;
        int times = 0, coins = 0;
        while (in >> name >> times >> coins) {
          for (int i = 0; i < kSourceCount; i++) // a name this firmware doesn't know is skipped
            if (name == balance::kSources[i].key) {
              earned.times[i] = (uint16_t)std::max(0, times);
              earned.coins[i] = (int16_t)coins;
            }
        }
        in.clear();
      }
      if (in.fail()) return false;
    }
  } catch (...) {
    return false;
  }
  if (version == 0 || s.water_goal <= 0) return false;
  upgrade(s, version);
  if (!by_key) {
    for (int i = 0; i < std::min(kCatalogCount, 32); i++)
      if (bit_is_set(room_bits, i)) s.room.owned[i] = 1;
    for (int spot = 0; spot < kRoomSpots; spot++) s.room.placed[spot] = room_spots[spot];
  }
  // A spot can only hold an item that exists, is owned and belongs in that spot (the UI looks items up by it).
  Room& room = s.room;
  for (int spot = 0; spot < kRoomSpots; spot++) {
    int item = room.placed[spot];
    bool fits = item >= 0 && item < kCatalogCount && room.owned[item] &&
                (kCatalog[item].kind == Kind::RoomItem || kCatalog[item].kind == Kind::Founder) &&
                (int)kCatalog[item].spot == spot;
    if (!fits) room.placed[spot] = -1;
  }
  int paper = room.wallpaper;
  if (paper >= 0 && !(paper < kCatalogCount && room.owned[paper] && kCatalog[paper].kind == Kind::Wallpaper))
    room.wallpaper = -1;
  for (int slot = 0; slot < kWearSlots; slot++) { // only an owned wearable, in its own slot
    int item = room.worn[slot];
    bool fits = item >= 0 && item < kCatalogCount && room.owned[item] && kCatalog[item].kind == Kind::Wearable &&
                (int)kCatalog[item].wear == slot;
    if (!fits) room.worn[slot] = -1;
  }
  if (room.fur >= 0 && !(room.fur < kCatalogCount && room.owned[room.fur] && kCatalog[room.fur].kind == Kind::Fur))
    room.fur = -1;
  int scene = room.scene;
  if (scene >= 0 && !(scene < kCatalogCount && room.owned[scene] && kCatalog[scene].kind == Kind::Scene))
    room.scene = -1;
  for (int type = 0; type < kActivityTypeSlots; type++) { // only an owned route, for its own activity type
    int item = room.route[type];
    if (item >= 0 && !(item < kCatalogCount && room.owned[item] && route_type(item) == type)) room.route[type] = -1;
  }
  // Saves from before the weight plan existed: start it at the first weigh-in.
  if (s.plan.pace <= 0) s.plan.pace = balance::kDefaultPaceKgWeek;
  if (s.plan.start_day < 0 && !s.weights.empty()) {
    s.plan.start_day = s.weights.front().day;
    s.plan.start_kg = s.weights.front().kg;
  }
  started_over_ = version < kFreshStartVersion;
  state = started_over_ ? fresh_start_from(s) : s;
  bool new_pantry = !started_over_ && !state.pantry_started; // a save from before the pantry: a week of kibble
  if (new_pantry) start_pantry();                            // (a fresh start gets it from begin())
  events_.clear();
  needs_save = started_over_ || new_pantry;
  return true;
}

} // namespace pet
