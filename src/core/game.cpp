#include "core/game.hpp"

#include <algorithm>
#include <cmath>

#include "core/balance.hpp"

namespace pet {
namespace B = balance;

const ActivityPreset kActivityPresets[] = {{"Walk", 30}, {"Gym", 45}, {"Yoga", 20}, {"Run", 30}};
const int kActivityPresetCount = sizeof(kActivityPresets) / sizeof(kActivityPresets[0]);

static const char* const kBossNames[] = {"Couch Goblin", "Snack Slime", "Sofa Dragon", "Snooze Ghost"};
const char* boss_name(int week) { return kBossNames[((week % 4) + 4) % 4]; }

enum QuestKind { QWaterNoon, QWaterGoal, QVitEarly, QAnyActivity, QMove45, QTasks2, QPet3, QWeigh, QCount };
static const char* const kQuestText[QCount] = {
    "Drink 2 glasses before noon", "Hit your water goal", "Take vitamins before 10:00",
    "Log an activity", "Move for 45 minutes", "Finish 2 tasks", "Pet the cat 3 times",
    "Log your weight",
};
constexpr int kQuestsPerDay = 3;

static int clampi(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
static int calendar_day(Time t) { return (int)(t >= 0 ? t / kDay : -((-t + kDay - 1) / kDay)); }

// ------------------------------------------------------------------ setup

void Game::new_game(Time now) {
  st = State{};
  st.adopted_at = now;
  st.last_day = day_of(now);
  st.water_goal = B::kWaterGoalGlasses;
  st.activity_goal = B::kActivityGoalMin;
  st.vitamins.push_back({"Multivitamin", B::kDefaultVitaminMin});
  update_boss(st.last_day);
  events_.clear();
  dirty = true;
}

DayLog& Game::log(int d) {
  DayLog& l = st.days[d];
  if (l.vit_minutes.size() < st.vitamins.size()) l.vit_minutes.resize(st.vitamins.size(), -1);
  return l;
}

const DayLog& Game::day(int d) const {
  static const DayLog empty;
  auto it = st.days.find(d);
  return it == st.days.end() ? empty : it->second;
}

void Game::emit(EventType t, int value, std::string text) {
  events_.push_back({t, value, std::move(text)});
  dirty = true;
}

std::vector<Event> Game::take_events() {
  std::vector<Event> out;
  out.swap(events_);
  return out;
}

// ------------------------------------------------------------------ rewards

int Game::xp_for_next_level() const { return B::kXpPerLevelStep * st.level; }

void Game::reward(int d, int xp, int coins, int damage) {
  DayLog& l = log(d);
  st.xp = std::max(0, st.xp + xp);
  st.coins = std::max(0, st.coins + coins);
  l.coins = std::max(0, l.coins + coins);

  update_boss(d);
  if (damage > 0 && st.boss.hp > 0) {
    st.boss.hp = std::max(0, st.boss.hp - damage);
    if (st.boss.hp == 0) {
      st.boss.defeated++;
      emit(EventType::BossDefeated, st.boss.week, boss_name(st.boss.week));
      reward(d, B::kRewardBoss.xp, B::kRewardBoss.coins, 0);
    }
  } else if (damage < 0 && st.boss.hp > 0) {
    st.boss.hp = std::min(st.boss.max_hp, st.boss.hp - damage);
  }

  while (st.xp >= xp_for_next_level()) {
    st.xp -= xp_for_next_level();
    st.level++;
    int bonus = B::kCoinsPerLevel * st.level;
    st.coins += bonus;
    l.coins += bonus;
    emit(EventType::LevelUp, st.level);
  }
  dirty = true;
}

void Game::update_boss(int d) {
  int w = week_of_day(d);
  if (st.boss.week == w) return;
  st.boss.week = w;
  st.boss.max_hp = B::kBossHp;
  st.boss.hp = B::kBossHp;
  emit(EventType::NewBoss, w, boss_name(w));
}

// ------------------------------------------------------------------ goals

static bool tasks_met(const State& st, int d) {
  for (const Task& t : st.tasks)
    if (t.day == d && t.done_day == -1) return false;
  return true;
}

static bool vitamins_met(const State& st, const DayLog& l) {
  for (size_t i = 0; i < st.vitamins.size(); i++)
    if (i >= l.vit_minutes.size() || l.vit_minutes[i] < 0) return false;
  return true;
}

int Game::daily_goals_met(int d) const {
  const DayLog& l = day(d);
  return (l.glasses() >= st.water_goal) + vitamins_met(st, l) +
         (l.active_minutes >= st.activity_goal) + tasks_met(st, d);
}

bool Game::perfect(int d) const { return daily_goals_met(d) == 4; }

std::vector<int> Game::quest_kinds(int d) const {
  std::vector<int> pool;
  for (int k = 0; k < QCount; k++)
    if (k != QVitEarly || !st.vitamins.empty()) pool.push_back(k);
  uint32_t seed = (uint32_t)d * 2654435761u + 12345u;
  std::vector<int> out;
  while ((int)out.size() < kQuestsPerDay && !pool.empty()) {
    seed = seed * 1664525u + 1013904223u;
    size_t i = (seed >> 16) % pool.size();
    out.push_back(pool[i]);
    pool.erase(pool.begin() + (long)i);
  }
  return out;
}

bool Game::quest_done(int kind, int d) const {
  const DayLog& l = day(d);
  switch (kind) {
    case QWaterNoon:
      return std::count_if(l.glass_minutes.begin(), l.glass_minutes.end(), [](int m) { return m < 12 * 60; }) >= 2;
    case QWaterGoal: return l.glasses() >= st.water_goal;
    case QVitEarly: {
      if (st.vitamins.empty()) return false;
      for (size_t i = 0; i < st.vitamins.size(); i++)
        if (i >= l.vit_minutes.size() || l.vit_minutes[i] < 0 || l.vit_minutes[i] >= 10 * 60) return false;
      return true;
    }
    case QAnyActivity: return l.activities >= 1;
    case QMove45: return l.active_minutes >= 45;
    case QTasks2: return l.tasks_done >= 2;
    case QPet3: return l.pets >= 3;
    case QWeigh: return l.weighed;
  }
  return false;
}

std::vector<Quest> Game::quests(Time now) const {
  int d = day_of(now);
  std::vector<Quest> out;
  const DayLog& l = day(d);
  auto kinds = quest_kinds(d);
  for (size_t i = 0; i < kinds.size(); i++)
    out.push_back({kinds[i], kQuestText[kinds[i]], ((l.quests_done >> i) & 1u) != 0});
  return out;
}

void Game::check_goals(Time now) {
  int d = day_of(now);
  DayLog& l = log(d);
  if (!l.checked_in) {
    l.checked_in = true;
    st.bond += B::kBondPerCheckIn;
  }
  auto kinds = quest_kinds(d);
  for (size_t i = 0; i < kinds.size(); i++) {
    if ((l.quests_done >> i) & 1u) continue;
    if (!quest_done(kinds[i], d)) continue;
    log(d).quests_done |= 1u << i;
    reward(d, B::kRewardQuest.xp, B::kRewardQuest.coins, B::kRewardQuest.damage);
    emit(EventType::QuestDone, (int)i, kQuestText[kinds[i]]);
  }
  if (!log(d).perfect && perfect(d)) {
    log(d).perfect = true;
    int bonus = log(d).coins;  // Perfect Day doubles the day's coins
    reward(d, B::kRewardPerfectDay.xp, bonus, B::kRewardPerfectDay.damage);
    emit(EventType::PerfectDay, bonus);
  }
  update_stage(now);
}

// Evaluate streaks once a day has ended.
void Game::close_day(int d) {
  DayLog& l = log(d);
  if (l.goals_closed) return;
  l.goals_closed = true;
  Streaks& s = st.streaks;
  s.water = l.glasses() >= st.water_goal ? s.water + 1 : 0;
  s.vitamins = vitamins_met(st, l) ? s.vitamins + 1 : 0;
  s.activity = l.active_minutes >= st.activity_goal ? s.activity + 1 : 0;
  s.tasks = tasks_met(st, d) ? s.tasks + 1 : 0;

  if (daily_goals_met(d) >= B::kGoalsForStreakDay) {
    s.overall++;
    s.best_overall = std::max(s.best_overall, s.overall);
    if (s.overall % B::kFreezeEveryDays == 0 && s.freezes < B::kMaxFreezes) {
      s.freezes++;
      emit(EventType::StreakFreezeEarned, s.freezes);
    }
  } else if (s.overall > 0 && s.freezes > 0) {
    s.freezes--;
    emit(EventType::StreakFreezeUsed, s.overall);
  } else {
    s.overall = 0;
  }
}

// ------------------------------------------------------------------ tick

void Game::tick(Time now) {
  int d = day_of(now);
  if (d > st.last_day) {
    for (int x = std::max(st.last_day, d - B::kKeepDays); x < d; x++) close_day(x);
    st.last_day = d;
    st.days.erase(st.days.begin(), st.days.lower_bound(d - B::kKeepDays));
    update_boss(d);
    emit(EventType::NewDay, d);
  }

  const int dm = day_minute(now);
  DayLog& l = log(d);

  for (size_t i = 0; i < st.vitamins.size(); i++) {
    if (dm >= st.vitamins[i].minute && l.vit_minutes[i] < 0 && !((l.vit_reminded >> i) & 1u)) {
      l.vit_reminded |= 1u << i;
      emit(EventType::VitaminDue, (int)i, st.vitamins[i].name);
    }
  }

  if (!l.weigh_reminded && dm >= B::kWeighInReminderMin && weight(now).weigh_in_due) {
    l.weigh_reminded = true;
    emit(EventType::WeighInDue);
  }

  for (Task& t : st.tasks) {
    if (t.done_day != -1 || t.reminded || t.due_minute < 0) continue;
    if ((t.day == d || t.day == -1) && dm >= t.due_minute) {
      t.reminded = true;
      emit(EventType::TaskDue, t.id, t.title);
    }
  }

  Alarm& a = st.alarm;
  const int cal = calendar_day(now);
  const int m = minute_of_day(now);
  if (a.enabled && !a.ringing && a.last_fired_day != cal && ((a.days_mask >> weekday_of_day(cal)) & 1u) &&
      m >= a.minute && m < a.minute + B::kAlarmRingMaxMin) {
    a.ringing = true;
    a.rang_at = now;
    a.last_fired_day = cal;
    emit(EventType::AlarmRinging);
  }
  if (a.snooze_until != 0 && now >= a.snooze_until) {
    a.snooze_until = 0;
    a.ringing = true;
    a.rang_at = now;
    emit(EventType::AlarmRinging);
  }
  if (a.ringing && now - a.rang_at >= B::kAlarmRingMaxMin * kMinute) {
    a.ringing = false;
    emit(EventType::AlarmStopped);
  }

  if (st.focus.active && now >= st.focus.end) {
    st.focus.active = false;
    st.focus.completed++;
    reward(d, B::kRewardFocus.xp, B::kRewardFocus.coins, B::kRewardFocus.damage);
    emit(EventType::FocusDone, B::kRewardFocus.coins);
  }

  update_stage(now);
}

// ------------------------------------------------------------------ actions

void Game::drink(Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& l = log(d);
  l.glass_minutes.push_back(day_minute(now));
  if (l.glasses() <= st.water_goal + B::kWaterRewardExtra)
    reward(d, B::kRewardGlass.xp, B::kRewardGlass.coins, B::kRewardGlass.damage);
  emit(EventType::Drank, log(d).glasses());
  check_goals(now);
}

bool Game::undo_drink(Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& l = log(d);
  if (l.glass_minutes.empty()) return false;
  int n = l.glasses();
  l.glass_minutes.pop_back();
  if (n <= st.water_goal + B::kWaterRewardExtra)
    reward(d, -B::kRewardGlass.xp, -B::kRewardGlass.coins, -B::kRewardGlass.damage);
  emit(EventType::UndidDrink, log(d).glasses());
  return true;
}

void Game::take_vitamin(int index, Time now) {
  tick(now);
  if (index < 0 || index >= (int)st.vitamins.size()) return;
  int d = day_of(now);
  DayLog& l = log(d);
  if (l.vit_minutes[index] >= 0) return;
  l.vit_minutes[index] = day_minute(now);
  reward(d, B::kRewardVitamin.xp, B::kRewardVitamin.coins, B::kRewardVitamin.damage);
  emit(EventType::PillTaken, index, st.vitamins[index].name);
  check_goals(now);
}

void Game::log_activity(int preset, Time now) {
  tick(now);
  if (preset < 0 || preset >= kActivityPresetCount) return;
  int d = day_of(now);
  DayLog& l = log(d);
  l.active_minutes += kActivityPresets[preset].minutes;
  l.activities++;
  if (l.first_activity_minute < 0) l.first_activity_minute = day_minute(now);
  reward(d, B::kRewardActivity.xp, B::kRewardActivity.coins, B::kRewardActivity.damage);
  emit(EventType::ActivityLogged, preset, kActivityPresets[preset].name);
  check_goals(now);
}

float Game::avg7(int d) const {
  float sum = 0;
  int n = 0;
  for (const WeightEntry& w : st.weights)
    if (w.day > d - 7 && w.day <= d) { sum += w.kg; n++; }
  if (n) return sum / (float)n;
  return st.weights.empty() ? 0.f : st.weights.back().kg;
}

WeightInfo Game::weight(Time now) const {
  WeightInfo w;
  int d = day_of(now);
  w.has_data = !st.weights.empty();
  w.shown_stage = st.shown_stage;
  if (!w.has_data) return w;
  w.latest = st.weights.back().kg;
  w.days_since = d - st.weights.back().day;
  w.avg7 = avg7(d);
  w.start = st.start_kg;
  w.goal = st.goal_kg;
  w.best_avg = st.best_avg;
  w.lost = st.start_kg - w.avg7;
  float span = st.start_kg - st.goal_kg;
  float p = span > 0.01f ? (st.start_kg - w.avg7) / span : 0.f;
  w.target_stage = clampi((int)std::floor(p * (B::kBodyStages - 1) + 1e-4f), 0, B::kBodyStages - 1);
  w.weigh_in_due = w.days_since >= B::kWeighInIntervalDays;
  return w;
}

void Game::update_stage(Time now) {
  int d = day_of(now);
  WeightInfo w = weight(now);
  if (!w.has_data || w.target_stage == st.shown_stage || st.stage_step_day == d) return;
  st.shown_stage += w.target_stage > st.shown_stage ? 1 : -1;  // one stage per day at most
  st.stage_step_day = d;
  emit(EventType::StageChanged, st.shown_stage);
}

void Game::log_weight(float kg, Time now) {
  tick(now);
  if (kg < 20.f || kg > 400.f) return;
  int d = day_of(now);
  bool first = st.weights.empty();
  auto it = std::find_if(st.weights.begin(), st.weights.end(), [d](const WeightEntry& w) { return w.day == d; });
  if (it != st.weights.end()) it->kg = kg;
  else st.weights.push_back({d, kg});
  std::sort(st.weights.begin(), st.weights.end(), [](auto& a, auto& b) { return a.day < b.day; });

  if (first) {
    st.start_kg = kg;
    st.goal_kg = std::round(kg * B::kDefaultGoalFraction * 10.f) / 10.f;
    st.best_avg = kg;
  }
  DayLog& l = log(d);
  if (!l.weighed) {
    l.weighed = true;
    reward(d, B::kRewardWeighIn.xp, B::kRewardWeighIn.coins, B::kRewardWeighIn.damage);
  }
  float a = avg7(d);
  if (!first && a < st.best_avg - 0.05f) {
    st.best_avg = a;
    emit(EventType::NewBestShape, (int)std::lround(a * 10));
  }
  int reached = (int)std::floor((st.start_kg - a) / B::kMilestoneKg + 1e-4f);
  while (st.milestones < reached) {
    st.milestones++;
    reward(d, B::kRewardMilestone.xp, B::kRewardMilestone.coins, B::kRewardMilestone.damage);
    emit(EventType::WeightMilestone, st.milestones);
  }
  emit(EventType::WeightLogged, (int)std::lround(kg * 10));
  check_goals(now);
}

void Game::set_weight_goal(float kg) {
  if (kg < 20.f || kg > 400.f) return;
  st.goal_kg = kg;
  dirty = true;
}

int Game::add_task(const std::string& title, int d, int due_minute) {
  Task t;
  t.id = st.next_task_id++;
  t.title = title;
  t.day = d;
  t.due_minute = due_minute;
  st.tasks.push_back(t);
  dirty = true;
  return t.id;
}

void Game::complete_task(int id, Time now) {
  tick(now);
  int d = day_of(now);
  for (Task& t : st.tasks) {
    if (t.id != id || t.done_day != -1) continue;
    t.done_day = d;
    log(d).tasks_done++;
    reward(d, B::kRewardTask.xp, B::kRewardTask.coins, B::kRewardTask.damage);
    emit(EventType::TaskDone, id, t.title);
    check_goals(now);
    return;
  }
}

void Game::pet(Time now) {
  int d = day_of(now);
  DayLog& l = log(d);
  l.pets++;
  if (l.pets <= B::kMaxPetsPerDay) st.bond += B::kBondPerPet;
  emit(EventType::Petted, l.pets);
  check_goals(now);
}

void Game::play(Time now) {
  int d = day_of(now);
  DayLog& l = log(d);
  l.pets++;
  if (l.pets <= B::kMaxPetsPerDay) st.bond += B::kBondPerPet;
  emit(EventType::Played, l.pets);
  check_goals(now);
}

void Game::focus_start(Time now) {
  if (st.focus.active) return;
  st.focus.active = true;
  st.focus.start = now;
  st.focus.end = now + B::kFocusMinutes * kMinute;
  emit(EventType::FocusStarted, B::kFocusMinutes);
}

void Game::focus_abort(Time) {
  if (!st.focus.active) return;
  st.focus.active = false;
  emit(EventType::FocusFailed);
}

void Game::alarm_dismiss(Time) {
  if (!st.alarm.ringing && st.alarm.snooze_until == 0) return;
  st.alarm.ringing = false;
  st.alarm.snooze_until = 0;
  emit(EventType::AlarmStopped);
}

void Game::alarm_snooze(Time now) {
  if (!st.alarm.ringing) return;
  st.alarm.ringing = false;
  st.alarm.snooze_until = now + B::kSnoozeMinutes * kMinute;
  dirty = true;
}

void Game::set_alarm(bool enabled, int minute) {
  minute = clampi(minute, 0, 24 * 60 - 1);
  if (minute != st.alarm.minute) st.alarm.last_fired_day = -1;
  st.alarm.enabled = enabled;
  st.alarm.minute = minute;
  dirty = true;
}

// ------------------------------------------------------------------ queries

std::vector<const Task*> Game::tasks_today(Time now) const {
  int d = day_of(now);
  std::vector<const Task*> out;
  for (const Task& t : st.tasks) {
    bool open = t.done_day == -1;
    bool for_today = t.day == d || t.day == -1 || (t.day < d && open);  // overdue ones carry over
    if (for_today && (open || t.done_day == d)) out.push_back(&t);
  }
  std::stable_sort(out.begin(), out.end(), [](const Task* a, const Task* b) {
    bool ad = a->done_day != -1, bd = b->done_day != -1;
    if (ad != bd) return !ad;
    int am = a->due_minute < 0 ? 99999 : a->due_minute, bm = b->due_minute < 0 ? 99999 : b->due_minute;
    return am < bm;
  });
  return out;
}

int Game::vitamins_taken(Time now) const {
  const DayLog& l = day(day_of(now));
  int n = 0;
  for (size_t i = 0; i < st.vitamins.size() && i < l.vit_minutes.size(); i++) n += l.vit_minutes[i] >= 0;
  return n;
}

Stats Game::stats(Time now) const {
  Stats s;
  const int d = day_of(now);
  const int dm = day_minute(now);
  const DayLog& l = day(d);

  // Hydration: 25 points lost for every glass behind the day's schedule.
  float frac = (float)(dm - B::kWaterRampStartMin) / (float)(B::kWaterRampEndMin - B::kWaterRampStartMin);
  float expected = st.water_goal * std::clamp(frac, 0.f, 1.f);
  float behind = std::max(0.f, expected - (float)l.glasses());
  s.hydration = clampi((int)std::lround(100.f - 25.f * behind), 0, 100);

  // Energy: today's movement plus half of yesterday's.
  float moved = (float)l.active_minutes + 0.5f * (float)day(d - 1).active_minutes;
  s.energy = clampi((int)std::lround(20.f + 80.f * moved / (float)std::max(1, st.activity_goal)), 0, 100);

  // Health: missed vitamin doses over the last week.
  int missed = 0;
  const int first_day = day_of(st.adopted_at);
  for (int dd = std::max(first_day, d - 7); dd < d; dd++) {
    const DayLog& ol = day(dd);
    for (size_t i = 0; i < st.vitamins.size(); i++)
      if (i >= ol.vit_minutes.size() || ol.vit_minutes[i] < 0) missed++;
  }
  for (size_t i = 0; i < st.vitamins.size(); i++)
    if ((i >= l.vit_minutes.size() || l.vit_minutes[i] < 0) && dm > st.vitamins[i].minute + B::kVitaminGraceMin)
      missed++;
  s.health = clampi(100 - B::kHealthPerMissedDose * missed, 0, 100);

  // Mood: today's tasks plus a little affection.
  auto tasks = tasks_today(now);
  int done = 0;
  for (const Task* t : tasks) done += t->done_day == d;
  int base = tasks.empty() ? 70 : 40 + 60 * done / (int)tasks.size();
  s.mood = clampi(base + std::min(20, l.pets * 5), 0, 100);

  if (weight(now).weigh_in_due) {
    s.hydration = (int)(s.hydration * B::kOverduePenalty);
    s.energy = (int)(s.energy * B::kOverduePenalty);
    s.health = (int)(s.health * B::kOverduePenalty);
    s.mood = (int)(s.mood * B::kOverduePenalty);
  }
  return s;
}

bool Game::is_night(Time now) const {
  int m = minute_of_day(now);
  return m >= B::kNightStartMin || m < B::kNightEndMin;
}

Mood Game::mood(Time now) const {
  if (is_night(now) && !st.alarm.ringing) return Mood::Sleep;
  Stats s = stats(now);
  int lowest = std::min({s.hydration, s.energy, s.health, s.mood});
  if (s.health < B::kSickHealth) return Mood::Sick;
  if (s.average() < B::kSadAverage || lowest < B::kSadMinimum) return Mood::Sad;
  if (s.average() >= B::kHappyAverage) return Mood::Happy;
  return Mood::Idle;
}

LifeStage Game::life_stage(Time now) const {
  int days = day_of(now) - day_of(st.adopted_at);
  if (days < B::kKittenDays) return LifeStage::Kitten;
  if (days < B::kYoungDays) return LifeStage::Young;
  if (days < B::kAdultDays) return LifeStage::Adult;
  return LifeStage::Elder;
}

int Game::bond_level() const { return st.bond / B::kBondPerLevel + 1; }

}  // namespace pet
