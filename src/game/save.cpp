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
#include <cstdio>
#include <sstream>

#include "game/game.hpp"

namespace pet {

// The version written into new saves, and the oldest one this firmware can still read and upgrade.
static constexpr int kSaveVersion = 1;
static constexpr int kOldestSaveVersion = 1;

// [1, 2, 3] -> "1,2,3"; an empty list -> "-"
static std::string join(const std::vector<int>& v) {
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
  if (!(in >> r.checkpoints)) in.clear(); // older saves: no trail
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

std::string Game::serialize() const {
  std::ostringstream o;
  const State& s = state;
  o << "version " << kSaveVersion << "\n";
  o << "adopted " << s.adopted_at << "\n";
  o << "last_day " << s.last_day << "\n";
  o << "goals " << s.water_goal << " " << s.activity_goal << "\n";
  o << "reminders " << s.weigh_in_minute << " " << s.activity_minute << "\n";
  o << "progress " << s.xp << " " << s.level << " " << s.coins << " " << s.bond << "\n";
  const Streaks& k = s.streaks;
  o << "streaks " << k.water << " " << k.vitamins << " " << k.activity << " " << k.tasks << " " << k.overall << " "
    << k.best_overall << " " << k.freezes << "\n";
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
  o << "focus_type " << s.focus.type << "\n";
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
  const int* vol = s.settings.volume;
  o << "volume " << vol[kSoundAlarm] << " " << vol[kSoundTouch] << " " << vol[kSoundMisc] << " " << vol[kSoundReminder]
    << "\n";
  o << "boss " << s.boss.week << " " << s.boss.hp << " " << s.boss.max_hp << " " << s.boss.defeated << "\n";
  const Room& r = s.room;
  o << "room " << r.owned;
  for (int spot : r.placed) o << " " << spot;
  o << "\n";
  o << "gifts " << r.gifts_waiting << " " << r.gifts_opened << "\n";
  for (const auto& [d, l] : s.days) {
    o << "day " << d << " " << l.active_minutes << " " << l.activities << " " << l.first_activity_minute << " "
      << l.tasks_done << " " << l.pets << " " << l.coins << " " << l.quests_done << " " << l.vit_reminded << " "
      << l.perfect << " " << l.weighed << " " << l.checked_in << " " << l.weigh_reminded << " " << l.goals_closed << " "
      << join(l.glass_minutes) << " " << join(l.vit_minutes) << " " << l.activity_xp << " " << l.water_reminded << " "
      << l.activity_reminded << " " << l.gifts_found << " " << l.pomodoro_rounds << " " << l.pomodoro_minutes << "\n";
  }
  return o.str();
}

// Reads into a fresh State and only replaces the real one if everything went well,
// so a broken save never leaves the game half-loaded.
bool Game::deserialize(const std::string& text) {
  State s;
  int version = 0; // 0 until the "version" line is read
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
      else if (key == "progress")
        in >> s.xp >> s.level >> s.coins >> s.bond;
      else if (key == "streaks") {
        Streaks& k = s.streaks;
        in >> k.water >> k.vitamins >> k.activity >> k.tasks >> k.overall >> k.best_overall >> k.freezes;
      } else if (key == "body")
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
      } else if (key == "focus_type") {
        in >> s.focus.type;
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
      } else if (key == "volume") {
        in >> s.settings.volume[kSoundAlarm] >> s.settings.volume[kSoundTouch] >> s.settings.volume[kSoundMisc];
        if (!in.fail() && !(in >> s.settings.volume[kSoundReminder])) in.clear(); // older saves: no reminder volume
      } else if (key == "boss")
        in >> s.boss.week >> s.boss.hp >> s.boss.max_hp >> s.boss.defeated;
      else if (key == "room") { // older saves have no room or gifts lines: the room starts empty
        in >> s.room.owned;
        for (int& spot : s.room.placed) in >> spot;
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
        l.glass_minutes = split(glasses);
        l.vit_minutes = split(vits);
        s.days[d] = l;
      }
      if (in.fail()) return false;
    }
  } catch (...) {
    return false;
  }
  if (version == 0 || s.water_goal <= 0) return false;
  upgrade(s, version);
  // A spot can only hold an item that exists, is owned and belongs in that spot (the UI looks items up by it).
  for (int spot = 0; spot < kRoomSpots; spot++) {
    int item = s.room.placed[spot];
    bool fits =
        item >= 0 && item < kRoomItemCount && bit_is_set(s.room.owned, item) && (int)kRoomItems[item].spot == spot;
    if (!fits) s.room.placed[spot] = -1;
  }
  // Saves from before the weight plan existed: start it at the first weigh-in.
  if (s.plan.pace <= 0) s.plan.pace = balance::kDefaultPaceKgWeek;
  if (s.plan.start_day < 0 && !s.weights.empty()) {
    s.plan.start_day = s.weights.front().day;
    s.plan.start_kg = s.weights.front().kg;
  }
  state = s;
  events_.clear();
  needs_save = false;
  return true;
}

} // namespace pet
