// Personality: what the cat becomes from your habits (Documentation/Economy/Overhaul_plan.md, section 6.6).
//
// Over the last balance::kTraitWindowDays days (today included), each trait counts the days its habit was kept:
//   - athletic: the activity goal met
//   - tidy:     balance::kTraitTidyTasks tasks done
//   - studious: balance::kTraitStudiousRounds focus rounds finished
//   - splashy:  the water goal met
// The cat has a trait while that count is at least balance::kTraitDaysNeeded, so it can have several, and loses one
// when the habit slips. A trait is a gate (Requirement::trait): its item is only sold to a cat that has it (one
// already bought is kept). Nothing is paid or saved: it is worked out from the days kept, so an undo changes it too.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

const char* trait_name(Trait trait) {
  static const char* const kNames[] = {"", "athletic", "tidy", "studious", "splashy"};
  return kNames[std::clamp((int)trait, 0, 4)];
}

const char* trait_habit(Trait trait) {
  switch (trait) {
  case Trait::Athletic:
    return "the activity goal met";
  case Trait::Tidy:
    return "3 tasks done";
  case Trait::Studious:
    return "2 focus rounds";
  case Trait::Splashy:
    return "the water goal met";
  default:
    return "";
  }
}

// True if the day's log keeps the trait's habit.
static bool kept_habit(const State& state, const DayLog& log, Trait trait) {
  switch (trait) {
  case Trait::Athletic:
    return state.activity_goal > 0 && log.active_minutes >= state.activity_goal;
  case Trait::Tidy:
    return log.tasks_done >= balance::kTraitTidyTasks;
  case Trait::Studious:
    return log.pomodoro_rounds >= balance::kTraitStudiousRounds;
  case Trait::Splashy:
    return state.water_goal > 0 && log.glasses() >= state.water_goal;
  default:
    return false;
  }
}

int Game::trait_days(Trait trait) const {
  int days = 0;
  for (int d = state.last_day - balance::kTraitWindowDays + 1; d <= state.last_day; d++)
    days += kept_habit(state, day(d), trait);
  return days;
}

bool Game::has_trait(Trait trait) const {
  return trait != Trait::None && trait_days(trait) >= balance::kTraitDaysNeeded;
}

Trait Game::main_trait() const {
  Trait best = Trait::None;
  int best_days = balance::kTraitDaysNeeded - 1;
  for (Trait trait : {Trait::Athletic, Trait::Tidy, Trait::Studious, Trait::Splashy}) {
    int days = trait_days(trait);
    if (days > best_days) best = trait, best_days = days;
  }
  return best;
}

} // namespace pet
