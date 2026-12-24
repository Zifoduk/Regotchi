// Learning the device: whether the tutorial still waits to be shown, and which pages' hints have been seen.
// What they say is the UI's (ui/overlays/tutorial.cpp, ui/hints.cpp); this only remembers it, in the save.
#include "game/game.hpp"

namespace pet {

void Game::finish_tutorial() {
  state.guide.tutorial_done = true;
  needs_save = true;
}

bool Game::hint_waiting(Hint hint) const {
  return state.guide.tutorial_done && !(state.guide.hints_seen & (1u << (int)hint));
}

void Game::see_hint(Hint hint) {
  state.guide.hints_seen |= 1u << (int)hint;
  needs_save = true;
}

void Game::restart_tutorial() {
  state.guide = Guide{};
  needs_save = true;
}

} // namespace pet
