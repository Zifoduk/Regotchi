// Seasons (Documentation/Economy/Overhaul_plan.md, section 6.8): six a year, two calendar months each.
//
//  - The season track: balance::kSeasonTiers tiers, one every balance::kSeasonTierXp XP earned in the season (all
//    XP counts, through pay() in features/economy.cpp). Each tier pays as it is reached: most a hit on the boss,
//    every 3rd a star, tiers 5, 15 and 25 two stars, and tiers 10, 20 and 30 the season's three items (or stars, if
//    the item is owned already). An undo that takes XP back below a tier takes its reward back too, the item too.
//  - The season's items are never sold. From two seasons later (balance::kSeasonBoxAfter) gifts and mystery boxes
//    can hold them, so missing one isn't for ever.
//  - Seasonal stock: each season's rug is sold only in its season.
//  - The season's boss: the boss of its last week is the season's own.
// A new season starts a new track (tick_season). The tiers already paid are kept.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

namespace {

struct Season {
  const char* name;
  const char* months;
  const char* items[3]; // the track's, at tiers 10, 20 and 30
  const char* rug;      // sold only in the season
  const char* boss;
  const char* boss_look;
};

const Season kSeasons[balance::kSeasonsPerYear] = {
    {"Snowfall",
     "January and February",
     {"snow_globe", "snowflake_garland", "wear_woolly_hat"},
     "rug_snow",
     "Blizzard Blob",
     "blizzard"},
    {"Blossom",
     "March and April",
     {"blossom_branch", "tulip_pot", "wear_flower_crown"},
     "rug_blossom",
     "Pollen Puff",
     "pollen"},
    {"Sunshine", "May and June", {"beach_ball", "sun_poster", "wear_sun_hat"}, "rug_sun", "Sunburn Slug", "sunslug"},
    {"Seaside",
     "July and August",
     {"shell_frame", "sandcastle", "wear_sailor_collar"},
     "rug_sea",
     "Sandcastle Crab",
     "crab"},
    {"Harvest",
     "September and October",
     {"pumpkin", "leaf_garland", "wear_autumn_scarf"},
     "rug_harvest",
     "Pumpkin Grump",
     "pumpkin"},
    {"Starlight",
     "November and December",
     {"star_lantern", "gift_pile", "wear_antlers"},
     "rug_starlight",
     "Tinsel Troll",
     "tinsel"},
};

int clamp_season(int season) {
  return std::clamp(season, 0, balance::kSeasonsPerYear - 1);
}

// What a tier pays when it has no item: its Payout.
Payout tier_payout(int tier) {
  if (tier % balance::kSeasonItemEvery == 0) return balance::kSeasonItemOwned;
  if (tier % 5 == 0) return balance::kSeasonTierStars;
  if (tier % 3 == 0) return balance::kSeasonTierStar;
  return balance::kSeasonTierHit;
}

} // namespace

int season_of_day(int day) {
  int year, month, date;
  date_of(day_start(day), year, month, date);
  return (month - 1) / 2;
}

int season_id(int day) {
  int year, month, date;
  date_of(day_start(day), year, month, date);
  return year * balance::kSeasonsPerYear + (month - 1) / 2;
}

const char* season_name(int season) {
  return kSeasons[clamp_season(season)].name;
}

const char* season_months(int season) {
  return kSeasons[clamp_season(season)].months;
}

int season_item(int season, int n) {
  const Season& s = kSeasons[clamp_season(season)];
  return find_catalog_entry(n >= 0 && n < 3 ? s.items[n] : s.rug);
}

std::string season_tier_reward(int season, int tier) {
  if (tier % balance::kSeasonItemEvery == 0)
    return kCatalog[season_item(season, tier / balance::kSeasonItemEvery - 1)].name;
  Payout pay = tier_payout(tier);
  if (pay.stars > 0) return std::to_string(pay.stars) + (pay.stars == 1 ? " star" : " stars");
  return "a hit on the boss (" + std::to_string(pay.damage) + ")";
}

// The boss of a week whose next Monday is in another season: the season's own.
static int finale_season(int week) {
  int monday = week * 7 - 3; // week_of_day(): weeks start on Mondays, day 0 was a Thursday
  if (season_id(monday) == season_id(monday + 7)) return -1;
  return season_of_day(monday);
}

const char* season_boss_name(int week) {
  int season = finale_season(week);
  return season < 0 ? nullptr : kSeasons[season].boss;
}

const char* season_boss_look(int week) {
  int season = finale_season(week);
  return season < 0 ? nullptr : kSeasons[season].boss_look;
}

// ------------------------------------------------------------ the track

int Game::season_tier() const {
  return std::min(balance::kSeasonTiers, state.season.xp / balance::kSeasonTierXp);
}

int Game::season_xp_in_tier() const {
  return season_tier() >= balance::kSeasonTiers ? 0 : state.season.xp % balance::kSeasonTierXp;
}

int Game::season_of_item(int item) const {
  if (item < 0 || item >= kCatalogCount) return -1;
  // Worked out once: the catalogue doesn't change, and the shop asks this for every entry (finding the seasons'
  // entries by key each time cost thousands of string compares a call).
  static const std::vector<int> kSeasonOf = [] {
    std::vector<int> season_of(kCatalogCount, -1);
    for (int season = 0; season < balance::kSeasonsPerYear; season++)
      for (int n = 0; n < 4; n++) {
        int entry = season_item(season, n);
        if (entry >= 0 && season_of[entry] < 0) season_of[entry] = season;
      }
    return season_of;
  }();
  return kSeasonOf[item];
}

bool Game::season_item_free(int item) const {
  int season = season_of_item(item);
  if (season < 0) return true;
  int now = state.season.id >= 0 ? state.season.id % balance::kSeasonsPerYear : season_of_day(state.last_day);
  int ago = (now - season + balance::kSeasonsPerYear) % balance::kSeasonsPerYear;
  return ago >= balance::kSeasonBoxAfter;
}

// A new season: a new track. The first one starts quietly with the game.
void Game::tick_season(Time now) {
  int id = season_id(day_of(now));
  if (id == state.season.id) return;
  bool first = state.season.id < 0;
  state.season = SeasonTrack{id, 0, 0};
  needs_save = true;
  if (!first) emit(EventType::SeasonStarted, season_of_day(day_of(now)), season_name(season_of_day(day_of(now))));
}

void Game::give_season_tier(int d, int tier) {
  int season = season_of_day(d);
  if (tier % balance::kSeasonItemEvery == 0) {
    int item = season_item(season, tier / balance::kSeasonItemEvery - 1);
    if (item >= 0 && !owns_item(item)) {
      give_item(item);
      state.season.items |= 1u << tier;
      emit(EventType::SeasonTier, tier, kCatalog[item].name);
      return;
    }
  }
  Payout pay = tier_payout(tier);
  earn(Source::SeasonTier, d, pay);
  emit(EventType::SeasonTier, tier, season_tier_reward(season, tier));
}

// Exactly undoes give_season_tier(): the item it gave, or what it paid.
void Game::take_season_tier(int d, int tier) {
  if (state.season.items & (1u << tier)) {
    state.season.items &= ~(1u << tier);
    int item = season_item(season_of_day(d), tier / balance::kSeasonItemEvery - 1);
    if (item >= 0) take_back_item(item);
    return;
  }
  unearn(Source::SeasonTier, d, tier_payout(tier));
}

// XP earned (or taken back) on day d moves the track, if d is in the season it is for.
void Game::advance_season(int d, int xp) {
  if (season_id(d) != state.season.id) return; // a day of another season (an undo just after it changed)
  int before = season_tier();
  state.season.xp = std::max(0, state.season.xp + xp);
  int after = season_tier();
  for (int tier = before + 1; tier <= after; tier++) give_season_tier(d, tier);
  for (int tier = before; tier > after; tier--) take_season_tier(d, tier);
}

} // namespace pet
