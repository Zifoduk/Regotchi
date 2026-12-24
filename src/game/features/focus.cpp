// Focus expedition: while you exercise, the cat goes off on an expedition themed after the activity (a nature
// walk, a dungeon of iron monsters, a dance-off...). It lasts the whole activity and runs on the activity timer's
// clock (it stands still while the timer is paused):
//   - checkpoints every balance::kCheckpointMinutes(Walk) minutes, each with a little loot
//   - the treasure at the end of the trip length (Settings > Expedition), which brings home a souvenir: the next
//     of the theme's souvenirs not found yet, or coins once all are found
//   - then an extra mile every balance::kExtraMileMinutes for as long as you keep going
//   - a personal best when the session outlasts the longest one of that type
// Finishing the activity keeps everything found so far; discarding it takes it all back.
//
// Each type has a second expedition to buy, a route (Kind::Route in the catalogue: kRoutes below). Chosen in the
// shop, trips of that type take it instead: other checkpoints, another treasure and six more souvenirs, whose bits
// come after the first expedition's in State::souvenirs.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

// In activity type order (kActivityTypes): Walk, Weights, Dance, Other.
static const ExpeditionTheme kThemes[] = {
    {"Nature walk",
     "reached",
     {"Park gate", "Duck pond", "Old oak", "Hilltop", "Waterfall", "Lighthouse"},
     "Hidden treasure",
     "Extra mile",
     {"Pine cone", "Duck feather", "Shiny pebble", "Acorn", "Trail map", "Seashell"}},
    {"Iron dungeon",
     "beaten",
     {"Dumbbell imp", "Kettlebell goblin", "Barbell troll", "Iron golem", "Plate dragon", "Gym titan"},
     "Champion's belt",
     "Bonus set",
     {"Sweatband", "Chalk bag", "Golden plate", "Lifting gloves", "Protein shaker", "Tiny trophy"}},
    {"Dance-off",
     "unlocked",
     {"Shuffle", "Spin", "Moonwalk", "Robot", "Splits", "Backflip"},
     "Golden disco ball",
     "Encore",
     {"Glow stick", "Sequin hat", "Vinyl record", "Disco shades", "Feather boa", "Mirror ball"}},
    {"Adventure",
     "reached",
     {"Meadow", "Forest", "Mountain pass", "Canyon", "Volcano", "Castle"},
     "Treasure chest",
     "Extra mile",
     {"Compass", "Old coin", "Crystal", "Map scrap", "Dragon scale", "Crown"}},
};
static const int kThemeCount = sizeof(kThemes) / sizeof(kThemes[0]);

// The routes: a catalogue entry each, for one activity type.
struct Route {
  const char* key;
  int type;
  ExpeditionTheme theme;
};
static const Route kRoutes[] = {
    {"route_beach",
     0,
     {"Beach walk",
      "reached",
      {"Sand dunes", "Rock pools", "Old pier", "Cliff path", "Shipwreck", "Sea cave"},
      "Pirate's chest",
      "Extra mile",
      {"Sand dollar", "Starfish", "Sea glass", "Message in a bottle", "Pearl", "Ship's bell"}}},
    {"route_tower",
     1,
     {"Titan's tower",
      "beaten",
      {"Stone guard", "Iron knight", "Bronze bull", "Marble giant", "Steel hydra", "Titan king"},
      "Titan's crown",
      "Bonus set",
      {"Iron ring", "Knight's badge", "Bull horn", "Marble chip", "Hydra tooth", "Titan's medal"}}},
    {"route_party",
     2,
     {"Street party",
      "unlocked",
      {"Step touch", "Grapevine", "Cha-cha", "Twist", "Breakdance", "Headspin"},
      "Golden sneakers",
      "Encore",
      {"Party popper", "Bandana", "Cassette", "Light-up shoes", "Boombox", "Neon crown"}}},
    {"route_sky",
     3,
     {"Sky voyage",
      "reached",
      {"Cloud dock", "Wind bridge", "Floating isle", "Storm gate", "Star harbour", "Moon port"},
      "Sky pearl",
      "Extra mile",
      {"Feather", "Cloud in a jar", "Kite", "Star map", "Moon rock", "Comet tail"}}},
};

static const Route* route_of(int item) {
  if (item < 0 || item >= kCatalogCount) return nullptr;
  for (const Route& route : kRoutes)
    if (std::string(route.key) == kCatalog[item].key) return &route;
  return nullptr;
}

int route_type(int item) {
  const Route* route = route_of(item);
  return route ? route->type : -1;
}

const ExpeditionTheme& expedition_theme(int type, int route) {
  type = std::clamp(type, 0, kThemeCount - 1);
  if (route > 0)
    for (const Route& r : kRoutes)
      if (r.type == type) return r.theme;
  return kThemes[type];
}

std::string souvenir_name(int type, int bit) {
  if (bit < 0 || bit >= balance::kSouvenirsPerTheme * balance::kExpeditionsPerType) return "";
  return expedition_theme(type, bit / balance::kSouvenirsPerTheme).souvenirs[bit % balance::kSouvenirsPerTheme];
}

int Game::route_chosen(int type) const {
  return type >= 0 && type < kActivityTypeSlots ? state.room.route[type] : -1;
}

const ExpeditionTheme& Game::trip_theme() const {
  return expedition_theme(state.focus.type, state.focus.route);
}

static int checkpoint_minutes(int type) {
  return type == 0 ? balance::kCheckpointMinutesWalk : balance::kCheckpointMinutes; // 0 = Walk
}

static void add_loot(TripReport& report, const balance::Reward& loot) {
  report.xp += loot.xp;
  report.coins += loot.coins;
  report.damage += loot.damage;
}

// Called when an activity starts.
void Game::focus_start(Time now) {
  if (state.focus.active) return;
  state.focus.active = true;
  state.focus.type = std::clamp(state.activity.type, 0, kActivityTypeSlots - 1);
  state.focus.route = route_chosen(state.focus.type) >= 0 ? 1 : 0; // the route chosen in the shop, if any
  state.focus.start = now;
  state.focus.end = now + state.settings.focus_minutes * kMinute; // the treasure, at the earliest (no pauses)
  state.focus.report = TripReport{};
  emit(EventType::FocusStarted, state.settings.focus_minutes, trip_theme().journey);
}

// Called when the activity ends: the cat comes home with everything it found. Without the treasure the trip was
// cut short. Home shows the report until it is tapped away.
void Game::focus_abort(Time now) {
  if (!state.focus.active) return;
  state.focus.active = false;
  TripReport& report = state.focus.report;
  report.minutes = activity_elapsed(now) / 60;
  report.failed = !report.treasure;
  if (report.failed)
    emit(EventType::FocusFailed, report.coins,
         report.coins > 0 ? "kept " + std::to_string(report.coins) + " coins" : std::string("no loot"));
  state.trip_unread = TripKind::Exercise;
  emit(EventType::TripDone, (int)TripKind::Exercise);
}

// The activity was thrown away, so nothing it earned stays: take back all the trip's loot and its souvenir.
void Game::focus_discard(Time now) {
  if (!state.focus.active) return;
  TripReport& report = state.focus.report;
  int d = day_of(now);
  unearn(Source::Checkpoint, d, report.checkpoints);
  unearn(Source::Treasure, d, report.treasure ? 1 : 0);
  unearn(Source::ExtraMile, d, report.extra_miles);
  unearn(Source::PersonalBest, d, report.best ? 1 : 0);
  if (report.souvenir >= 0) state.souvenirs[state.focus.type] &= ~(1u << report.souvenir);
  if (report.treasure) state.focus.completed = std::max(0, state.focus.completed - 1);
  report = TripReport{};
  focus_abort(now);
}

void Game::focus_cancel() {
  if (!state.focus.active) return;
  state.focus.active = false;
  needs_save = true;
}

void Game::set_focus_minutes(int minutes) {
  state.settings.focus_minutes = std::clamp(minutes, balance::kFocusMinSetting, balance::kFocusMaxSetting);
  needs_save = true;
}

// The length is fixed when the trip starts, so changing the setting meanwhile doesn't move the treasure.
int Game::focus_trip_seconds() const {
  return (int)(state.focus.end - state.focus.start);
}

// The checkpoints come every few minutes, strictly before the treasure.
int Game::checkpoint_count() const {
  int every = checkpoint_minutes(state.focus.type) * kMinute;
  int count = (focus_trip_seconds() - 1) / every;
  return std::clamp(count, 0, balance::kMaxCheckpoints);
}

int Game::checkpoint_seconds(int checkpoint) const {
  return checkpoint * checkpoint_minutes(state.focus.type) * kMinute;
}

// Exercise seconds still needed to reach the treasure.
int Game::focus_seconds_left(Time now) const {
  if (!state.focus.active) return 0;
  return std::max(0, focus_trip_seconds() - activity_elapsed(now));
}

TrailNext Game::trail_next(Time now) const {
  const TripReport& report = state.focus.report;
  const ExpeditionTheme& theme = trip_theme();
  int elapsed = activity_elapsed(now);
  TrailNext next;
  if (report.checkpoints < checkpoint_count()) {
    next.name = theme.checkpoints[report.checkpoints];
    next.seconds = checkpoint_seconds(report.checkpoints + 1) - elapsed;
  } else if (!report.treasure) {
    next.name = theme.treasure;
    next.seconds = focus_trip_seconds() - elapsed;
  } else {
    int mile = report.extra_miles + 1;
    next.name = std::string(theme.extra) + " " + std::to_string(mile);
    next.seconds = focus_trip_seconds() + mile * balance::kExtraMileMinutes * kMinute - elapsed;
  }
  next.seconds = std::max(0, next.seconds);
  return next;
}

int Game::souvenirs_found(int type) const {
  if (type < 0 || type >= kActivityTypeSlots) return 0;
  int found = 0;
  for (int i = 0; i < balance::kSouvenirsPerTheme * balance::kExpeditionsPerType; i++)
    if (state.souvenirs[type] & (1u << i)) found++;
  return found;
}

int Game::souvenirs_possible(int type) const {
  bool route_owned = false;
  for (const Route& route : kRoutes)
    if (route.type == type && owns_item(find_catalog_entry(route.key))) route_owned = true;
  return balance::kSouvenirsPerTheme * (route_owned ? 2 : 1);
}

// The treasure brings home the expedition's next souvenir not found yet (a route's are the bits after the first
// expedition's); once all are found, nothing.
void Game::bring_home_souvenir() {
  TripReport& report = state.focus.report;
  int type = state.focus.type;
  int first = state.focus.route * balance::kSouvenirsPerTheme;
  for (int i = first; i < first + balance::kSouvenirsPerTheme; i++) {
    if (state.souvenirs[type] & (1u << i)) continue;
    state.souvenirs[type] |= 1u << i;
    report.souvenir = i;
    emit(EventType::SouvenirFound, i, souvenir_name(type, i));
    return;
  }
}

// Once a second: the checkpoints, the treasure, extra miles and a personal best, as the exercise adds up.
void Game::tick_focus(Time now) {
  if (!state.focus.active) return;
  if (!state.activity.active) {
    focus_cancel(); // a trip with no exercise behind it (a save from when face down started one)
    return;
  }
  TripReport& report = state.focus.report;
  const ExpeditionTheme& theme = trip_theme();
  int d = day_of(now);
  int elapsed = activity_elapsed(now);

  while (report.checkpoints < checkpoint_count() && elapsed >= checkpoint_seconds(report.checkpoints + 1)) {
    add_loot(report, earn(Source::Checkpoint, d));
    report.checkpoints++;
    emit(EventType::Checkpoint, balance::kRewardCheckpoint.coins,
         std::string(theme.checkpoints[report.checkpoints - 1]) + " " + theme.verb);
  }

  if (!report.treasure && elapsed >= focus_trip_seconds()) {
    add_loot(report, earn(Source::Treasure, d));
    report.treasure = true;
    state.focus.completed++;
    emit(EventType::FocusDone, balance::kRewardFocus.coins, theme.treasure);
    bring_home_souvenir();
  }

  if (report.treasure) {
    int miles = (elapsed - focus_trip_seconds()) / (balance::kExtraMileMinutes * kMinute);
    while (report.extra_miles < miles) {
      add_loot(report, earn(Source::ExtraMile, d));
      report.extra_miles++;
      emit(EventType::ExtraMile, balance::kRewardExtraMile.coins,
           std::string(theme.extra) + " " + std::to_string(report.extra_miles));
    }
  }

  // A personal best: longer than the longest session of this type, once that one was worth beating.
  int best = state.best_minutes[state.focus.type];
  if (!report.best && best >= balance::kPersonalBestMinMinutes && elapsed / kMinute > best) {
    add_loot(report, earn(Source::PersonalBest, d));
    report.best = true;
    emit(EventType::PersonalBest, best, kActivityTypes[state.focus.type]);
  }
}

} // namespace pet
