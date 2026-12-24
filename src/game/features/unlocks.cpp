// Unlock rules: one Requirement for everything that waits for something (Overhaul_plan.md, section 6.1).
//
// The catalogue's gates are in balance::kCatalogRules. check() gives the first thing still missing, so the shop can
// say "Needs bond 4" and Progress can show what comes next. Later the rooms, features and seasons use it too.
#include "game/game.hpp"

namespace pet {

Missing Game::check(const Requirement& need) const {
  if (level() < need.level) return {Gate::Level, need.level};
  if (bond_level() < need.bond_level) return {Gate::Bond, need.bond_level};
  if (state.streaks.best_overall < need.best_streak) return {Gate::Streak, need.best_streak};
  if (state.boss.defeated < need.bosses) return {Gate::Bosses, need.bosses};
  if ((int)life_stage_on(state.last_day) < (int)need.stage) return {Gate::Stage, (int)need.stage};
  if (trophies_won() < need.trophies) return {Gate::Trophies, need.trophies};
  if (state.focus.completed < need.treasures) return {Gate::Treasures, need.treasures};
  if (need.trait != Trait::None && !has_trait(need.trait)) return {Gate::Trait, (int)need.trait};
  return {};
}

} // namespace pet
