// The catalogue: everything that can be owned, the shop, mystery gifts and boss loot. This is where coins and stars
// get spent (Documentation/Economy/Overhaul_plan.md, section 5.3).
//
//  - The room on Home has a few spots (two on the wall, one on the floor, a rug); each holds one item. Its wall can
//    be papered with a wallpaper.
//  - The shop sells common and rare entries for coins (some for stars too). Each has a gate: a level, and sometimes
//    a bond level, a streak, bosses beaten or the cat's age (balance::kCatalogRules, features/unlocks.cpp).
//  - Legendary items are never sold: they only come in mystery gifts or as loot from a beaten weekly boss.
//    Founder items are never sold either: a founder's cat (one from before the game started again) has them.
//  - The pantry's food, treats and boosts are entries too, held up to their stack (features/pantry.cpp uses them).
//  - Mystery gift: a quest done has a chance of the cat finding a wrapped present (a Perfect Day always brings
//    one), at most balance::kMaxGiftsPerDay a day. It waits on the floor until tapped. Its rarity is rolled; it holds
//    an entry of that rarity the user hasn't got and could buy now (or one never sold), or else a toy. Boss loot
//    follows the same rule, so nothing free ever jumps a gate.
//
// Gifts follow quests and Perfect Days. An undo can take those back, but not the gift: there is at most
// kMaxGiftsPerDay a day, so it can't be farmed.
// What a gift holds is only picked when it is opened, so there is nothing to re-roll.
#include <algorithm>
#include <string>
#include <vector>

#include "game/game.hpp"

namespace pet {

// The first 12 are the room items of the first version, in its order: older firmware reads the first 32 by number.
const CatalogEntry kCatalog[] = {
    {"rug_round", "Round rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    {"plant", "Potted plant", Kind::RoomItem, RoomSpot::Floor, Rarity::Common},
    {"fish_picture", "Fish picture", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Common},
    {"clock", "Wall clock", Kind::RoomItem, RoomSpot::WallRight, Rarity::Common},
    {"scratch_post", "Scratching post", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"rug_star", "Star rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Rare},
    {"moon_poster", "Moon poster", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Rare},
    {"fish_bowl", "Fish bowl", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"bunting", "Bunting", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"golden_fish", "Golden fish", Kind::RoomItem, RoomSpot::WallRight, Rarity::Legendary},
    {"rug_royal", "Royal rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Legendary},
    {"rainbow_lamp", "Rainbow lamp", Kind::RoomItem, RoomSpot::Floor, Rarity::Legendary},
    {"cushion", "Cushion", Kind::RoomItem, RoomSpot::Floor, Rarity::Common},
    {"rug_stripes", "Striped rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    {"flower_frame", "Flower frame", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Common},
    {"wall_shelf", "Little shelf", Kind::RoomItem, RoomSpot::WallRight, Rarity::Common},
    {"yarn_basket", "Yarn basket", Kind::RoomItem, RoomSpot::Floor, Rarity::Common},
    {"cat_tree", "Cat tree", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"star_garland", "Star garland", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"aquarium", "Aquarium", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"record_player", "Record player", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"rug_moon", "Moon rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Rare},
    {"mirror", "Round mirror", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Rare},
    {"floor_lamp", "Floor lamp", Kind::RoomItem, RoomSpot::Floor, Rarity::Common},
    {"map_poster", "Treasure map", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Rare},
    {"trophy_shelf", "Trophy shelf", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"cactus", "Cactus", Kind::RoomItem, RoomSpot::Floor, Rarity::Common},
    {"rug_cloud", "Cloud rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Rare},
    {"crown_cushion", "Crown cushion", Kind::RoomItem, RoomSpot::Floor, Rarity::Legendary},
    {"neon_fish", "Neon fish", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Legendary},
    {"founder_plaque", "Founder's plaque", Kind::Founder, RoomSpot::WallRight, Rarity::Legendary},
    {"lantern", "Paper lantern", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"wall_stripes", "Striped wallpaper", Kind::Wallpaper, RoomSpot::WallLeft, Rarity::Common},
    {"wall_dots", "Dotty wallpaper", Kind::Wallpaper, RoomSpot::WallLeft, Rarity::Common},
    {"wall_wood", "Wood panels", Kind::Wallpaper, RoomSpot::WallLeft, Rarity::Common},
    {"wall_stars", "Starry wallpaper", Kind::Wallpaper, RoomSpot::WallLeft, Rarity::Rare},
    {"wall_tiles", "Tiles", Kind::Wallpaper, RoomSpot::WallLeft, Rarity::Rare},
    {"wall_night", "Night sky", Kind::Wallpaper, RoomSpot::WallLeft, Rarity::Rare},
    // The pantry (features/pantry.cpp): bought again and again, up to `stack` held
    {"food_kibble", "Kibble", Kind::Food, RoomSpot::Floor, Rarity::Common, 14, Effect::Kibble},
    {"food_fish", "Fish dinner", Kind::Food, RoomSpot::Floor, Rarity::Common, 5, Effect::FishDinner},
    {"food_feast", "Feast", Kind::Food, RoomSpot::Floor, Rarity::Rare, 3, Effect::Feast},
    {"treat_catnip", "Catnip", Kind::Treat, RoomSpot::Floor, Rarity::Common, 5, Effect::Catnip},
    {"treat_sardine", "Sardine", Kind::Treat, RoomSpot::Floor, Rarity::Common, 5, Effect::Sardine},
    {"treat_yarn", "Ball of yarn", Kind::Treat, RoomSpot::Floor, Rarity::Common, 5, Effect::Yarn},
    {"boost_tea", "Focus tea", Kind::Boost, RoomSpot::Floor, Rarity::Rare, 3, Effect::FocusTea},
    {"boost_bait", "Boss bait", Kind::Boost, RoomSpot::Floor, Rarity::Rare, 3, Effect::BossBait},
    {"boost_charm", "Lucky charm", Kind::Boost, RoomSpot::Floor, Rarity::Rare, 3, Effect::LuckyCharm},
    // Wearables: drawn over the cat (the cat only wears them once it trusts you: bond levels)
    {"wear_collar", "Red collar", Kind::Wearable, RoomSpot::Floor, Rarity::Common, 1, Effect::None, WearSlot::Neck},
    {"wear_bow", "Pink bow", Kind::Wearable, RoomSpot::Floor, Rarity::Common, 1, Effect::None, WearSlot::Head},
    {"wear_bandana", "Bandana", Kind::Wearable, RoomSpot::Floor, Rarity::Common, 1, Effect::None, WearSlot::Neck},
    {"wear_party_hat", "Party hat", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Head},
    {"wear_glasses", "Round glasses", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Face},
    {"wear_bell", "Bell collar", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Neck},
    {"wear_beret", "Beret", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Head},
    {"wear_sunglasses", "Sunglasses", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Face},
    {"wear_cape", "Hero cape", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Neck},
    {"wear_crown", "Little crown", Kind::Wearable, RoomSpot::Floor, Rarity::Legendary, 1, Effect::None, WearSlot::Head},
    {"wear_elder_scarf", "Wise scarf", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Neck},
    {"founder_scarf", "Founder's scarf", Kind::Wearable, RoomSpot::Floor, Rarity::Legendary, 1, Effect::None,
     WearSlot::Neck},
    // Fur colours: the cat's coat, one at a time (painted into its pictures: ui/widgets.cpp)
    {"fur_ginger", "Ginger coat", Kind::Fur, RoomSpot::Floor, Rarity::Rare},
    {"fur_grey", "Grey coat", Kind::Fur, RoomSpot::Floor, Rarity::Rare},
    {"fur_cream", "Cream coat", Kind::Fur, RoomSpot::Floor, Rarity::Rare},
    {"fur_night", "Night coat", Kind::Fur, RoomSpot::Floor, Rarity::Rare},
    {"fur_golden", "Golden coat", Kind::Fur, RoomSpot::Floor, Rarity::Rare},
    // Scenes: a whole other room for Home, stars only (the room items and wallpaper are kept for the first room)
    {"scene_garden", "Garden", Kind::Scene, RoomSpot::Floor, Rarity::Rare},
    {"scene_bedroom", "Cosy bedroom", Kind::Scene, RoomSpot::Floor, Rarity::Rare},
    {"scene_attic", "Attic hideout", Kind::Scene, RoomSpot::Floor, Rarity::Rare},
    {"scene_castle", "Castle hall", Kind::Scene, RoomSpot::Floor, Rarity::Rare},
    // Upgrades: a better version of a room item, for its spot; the item itself must be owned first (kUpgrades)
    {"plant_leafy", "Leafy plant", Kind::RoomItem, RoomSpot::Floor, Rarity::Common},
    {"plant_flowering", "Flowering plant", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"clock_cuckoo", "Cuckoo clock", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"scratch_tower", "Scratch tower", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"fish_bowl_castle", "Castle bowl", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    // Expedition routes: a second trip for one activity type (features/focus.cpp, kRoutes)
    {"route_beach", "Beach walk", Kind::Route, RoomSpot::Floor, Rarity::Rare},
    {"route_tower", "Titan's tower", Kind::Route, RoomSpot::Floor, Rarity::Rare},
    {"route_party", "Street party", Kind::Route, RoomSpot::Floor, Rarity::Rare},
    {"route_sky", "Sky voyage", Kind::Route, RoomSpot::Floor, Rarity::Rare},
    // Trait items: only for a cat with that personality (features/traits.cpp)
    {"wear_sweatband", "Sweatband", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Head},
    {"wear_bow_tie", "Bow tie", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Neck},
    {"wear_reading_glasses", "Reading glasses", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None,
     WearSlot::Face},
    {"wear_goggles", "Swim goggles", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Face},
    // Season items: three from each season's track (never sold; in gifts two seasons later), then each season's rug,
    // sold only in its season (features/seasons.cpp, kSeasons)
    {"snow_globe", "Snow globe", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"snowflake_garland", "Snowflakes", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"wear_woolly_hat", "Woolly hat", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Head},
    {"blossom_branch", "Blossom branch", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Rare},
    {"tulip_pot", "Tulips", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"wear_flower_crown", "Flower crown", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None,
     WearSlot::Head},
    {"beach_ball", "Beach ball", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"sun_poster", "Sun poster", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Rare},
    {"wear_sun_hat", "Sun hat", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Head},
    {"shell_frame", "Shell frame", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Rare},
    {"sandcastle", "Sandcastle", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"wear_sailor_collar", "Sailor collar", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None,
     WearSlot::Neck},
    {"pumpkin", "Pumpkin", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"leaf_garland", "Autumn leaves", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"wear_autumn_scarf", "Autumn scarf", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None,
     WearSlot::Neck},
    {"star_lantern", "Star lantern", Kind::RoomItem, RoomSpot::WallRight, Rarity::Rare},
    {"gift_pile", "Pile of gifts", Kind::RoomItem, RoomSpot::Floor, Rarity::Rare},
    {"wear_antlers", "Antlers", Kind::Wearable, RoomSpot::Floor, Rarity::Rare, 1, Effect::None, WearSlot::Head},
    {"rug_snow", "Snowy rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    {"rug_blossom", "Blossom rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    {"rug_sun", "Sunny rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    {"rug_sea", "Wavy rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    {"rug_harvest", "Harvest rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    {"rug_starlight", "Starlight rug", Kind::RoomItem, RoomSpot::Rug, Rarity::Common},
    // The elder's portrait: the cat's own picture for the wall, the end of the 6-month arc (plan 6.4)
    {"elder_portrait", "Elder portrait", Kind::RoomItem, RoomSpot::WallLeft, Rarity::Rare},
};
const int kCatalogCount = (int)(sizeof(kCatalog) / sizeof(kCatalog[0]));
static_assert(sizeof(kCatalog) / sizeof(kCatalog[0]) ==
                  sizeof(balance::kCatalogRules) / sizeof(balance::kCatalogRules[0]),
              "every catalogue entry needs a line in balance::kCatalogRules");
static_assert(sizeof(kCatalog) / sizeof(kCatalog[0]) <= kCatalogSlots, "Room::owned holds kCatalogSlots entries");

int find_catalog_entry(const std::string& key) {
  for (int i = 0; i < kCatalogCount; i++)
    if (key == kCatalog[i].key) return i;
  return -1;
}

// Upgrades and what each needs owned first (each about twice its base's price, in balance::kCatalogRules).
struct Upgrade {
  const char* key;
  const char* base;
};
static const Upgrade kUpgrades[] = {
    {"plant_leafy", "plant"},          {"plant_flowering", "plant_leafy"}, {"clock_cuckoo", "clock"},
    {"scratch_tower", "scratch_post"}, {"fish_bowl_castle", "fish_bowl"},
};

int upgrade_base(int item) {
  if (item < 0 || item >= kCatalogCount) return -1;
  static const std::vector<int> kBaseOf = [] { // worked out once, like Game::season_of_item()
    std::vector<int> base_of(kCatalogCount, -1);
    for (const Upgrade& upgrade : kUpgrades) {
      int entry = find_catalog_entry(upgrade.key);
      if (entry >= 0) base_of[entry] = find_catalog_entry(upgrade.base);
    }
    return base_of;
  }();
  return kBaseOf[item];
}

bool is_consumable(Kind kind) {
  return kind == Kind::Food || kind == Kind::Treat || kind == Kind::Boost;
}

const char* rarity_name(Rarity rarity) {
  static const char* const kNames[] = {"Common", "Rare", "Legendary"};
  return kNames[(int)rarity];
}

static bool valid_item(int item) {
  return item >= 0 && item < kCatalogCount;
}

// Founder items: never sold, only a founder's cat has them (a room item, and the founder's scarf).
bool founders_only(int item) {
  return kCatalog[item].kind == Kind::Founder || std::string(kCatalog[item].key).rfind("founder_", 0) == 0;
}

// What gifts and loot can hold: room items, wallpapers, wearables and the pantry's treats. Not founder items, not
// fur colours or scenes (star buys you choose), and not kibble (the daily food is the upkeep, so it is bought).
static bool giftable(int item) {
  Kind kind = kCatalog[item].kind;
  return !founders_only(item) && kind != Kind::Fur && kind != Kind::Scene && kCatalog[item].effect != Effect::Kibble;
}

// Room items, wallpapers and founder items are put up somewhere; consumables are not.
static bool has_place(int item) {
  return !is_consumable(kCatalog[item].kind);
}

// Where an entry goes when it is put up: its spot in the room, the wall, on the cat, or its coat.
static int& place_of(Room& room, int item) {
  switch (kCatalog[item].kind) {
  case Kind::Wallpaper:
    return room.wallpaper;
  case Kind::Wearable:
    return room.worn[(int)kCatalog[item].wear];
  case Kind::Fur:
    return room.fur;
  case Kind::Scene:
    return room.scene;
  case Kind::Route:
    return room.route[std::max(0, route_type(item))];
  default:
    return room.placed[(int)kCatalog[item].spot];
  }
}
static int place_of(const Room& room, int item) {
  return place_of(const_cast<Room&>(room), item);
}

// Scrambles a number so that nearby seeds (day 10, day 11...) give unrelated results.
static uint32_t mix(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

// ------------------------------------------------------------ questions

bool Game::owns_item(int item) const {
  return valid_item(item) && state.room.owned[item] > 0;
}

int Game::owned_count(int item) const {
  return valid_item(item) ? state.room.owned[item] : 0;
}

// True if one more can be held: a thing not owned yet, or a consumable below its stack.
static bool room_for_one_more(const Game& game, int item) {
  return item >= 0 && item < kCatalogCount && game.owned_count(item) < kCatalog[item].stack;
}

Price Game::item_price(int item) const {
  return valid_item(item) ? balance::kCatalogRules[item].price : Price{};
}

int Game::item_level(int item) const {
  return valid_item(item) ? balance::kCatalogRules[item].need.level : 0;
}

// Its gate, then for an upgrade the entry it upgrades (which must be owned: "Needs the Potted plant first").
Missing Game::item_missing(int item) const {
  if (!valid_item(item)) return {};
  Missing missing = check(balance::kCatalogRules[item].need);
  int base = upgrade_base(item);
  if (missing.met() && base >= 0 && !owns_item(base)) return {Gate::Base, base};
  int season = season_of_item(item); // a season's rug is only sold in its season
  if (missing.met() && season >= 0 && item_price(item).sold() && season != season_of_day(state.last_day))
    return {Gate::Season, season};
  return missing;
}

bool Game::item_unlocked(int item) const {
  return item_price(item).sold() && item_missing(item).met();
}

// ------------------------------------------------------------ the featured stock (plan 5.3)

bool Game::item_featured(int item) const {
  if (!valid_item(item) || state.featured.week != week_of_day(state.last_day) || item_unlocked(item) ||
      !room_for_one_more(*this, item))
    return false;
  return std::find(std::begin(state.featured.items), std::end(state.featured.items), item) !=
         std::end(state.featured.items);
}

bool Game::item_buyable(int item) const {
  return item_unlocked(item) || item_featured(item);
}

// Of the entries still locked by a gate of their own (a level, bond, a streak...), the kFeaturedFrom nearest by
// level, and kFeaturedItems of them in an order the week number picks. Not upgrades, whose base must be owned first,
// nor season rugs, which are sold only in their season: those gates are what they are about.
void Game::pick_featured(int day) {
  std::vector<int> locked;
  for (int item = 0; item < kCatalogCount; item++)
    if (item_price(item).sold() && !is_consumable(kCatalog[item].kind) && room_for_one_more(*this, item) &&
        !item_unlocked(item) && upgrade_base(item) < 0 && season_of_item(item) < 0)
      locked.push_back(item);
  std::stable_sort(locked.begin(), locked.end(), [this](int a, int b) { return item_level(a) < item_level(b); });
  if ((int)locked.size() > balance::kFeaturedFrom) locked.resize(balance::kFeaturedFrom);
  Featured& featured = state.featured;
  featured = Featured{};
  featured.week = week_of_day(day);
  uint32_t seed = (uint32_t)featured.week * 2654435761u + 4057u;
  for (int slot = 0; slot < balance::kFeaturedItems && !locked.empty(); slot++) {
    seed = seed * 1664525u + 1013904223u; // a simple pseudo-random number generator
    size_t i = (seed >> 16) % locked.size();
    featured.items[slot] = locked[i];
    locked.erase(locked.begin() + (long)i);
  }
  needs_save = true;
}

bool Game::can_afford(Price price) const {
  return state.wallet.coins >= price.coins && state.wallet.stars >= price.stars;
}

int Game::placed_item(RoomSpot spot) const {
  return state.room.placed[(int)spot];
}

int Game::wallpaper() const {
  return state.room.wallpaper;
}

bool Game::item_in_use(int item) const {
  return owns_item(item) && has_place(item) && place_of(state.room, item) == item;
}

int Game::next_unlock() const {
  int next = -1;
  for (int item = 0; item < kCatalogCount; item++) {
    if (!item_price(item).sold() || item_unlocked(item)) continue;
    if (next < 0 || item_level(item) < item_level(next)) next = item;
  }
  return next;
}

// ------------------------------------------------------------ the shop

bool Game::buy_item(int item, Time now) {
  tick(now);
  if (!item_buyable(item) || !room_for_one_more(*this, item) || !can_afford(item_price(item))) return false;
  Price price = item_price(item);
  state.wallet.coins -= price.coins;
  state.wallet.stars -= price.stars;
  give_item(item);
  int base = upgrade_base(item); // an upgrade takes its base's place if the base was up
  if (base >= 0 && item_in_use(base)) place_of(state.room, item) = item;
  emit(EventType::ItemBought, item, kCatalog[item].name);
  return true;
}

// Undoes buy_item(): buying only fills an empty place (or an upgrade takes its base's), so emptying it again (or
// giving the base its place back) puts the room back as it was.
void Game::undo_buy(int item, Time now) {
  tick(now);
  if (!owns_item(item) || !item_price(item).sold()) return;
  Price price = item_price(item);
  state.wallet.coins += price.coins;
  state.wallet.stars += price.stars;
  take_back_item(item);
}

// Undoes give_item(): one less, and its place emptied (or given back to the base it upgraded) if it was up.
void Game::take_back_item(int item) {
  if (!owns_item(item)) return;
  state.room.owned[item]--; // a consumable: one less; a thing: not owned any more
  if (has_place(item)) {
    int& place = place_of(state.room, item);
    int base = upgrade_base(item);
    if (place == item) place = base >= 0 && owns_item(base) ? base : -1; // an upgrade gives its base its place back
  }
  needs_save = true;
}

void Game::place_item(int item) {
  if (!owns_item(item) || !has_place(item)) return;
  int& place = place_of(state.room, item);
  place = place == item ? -1 : item;
  needs_save = true;
}

void Game::give_item(int item) {
  if (!valid_item(item) || !room_for_one_more(*this, item)) return;
  state.room.owned[item]++;
  if (has_place(item)) {
    int& place = place_of(state.room, item);
    if (place < 0) place = item;
  }
  needs_save = true;
}

void Game::give_founder_items() {
  for (int item = 0; item < kCatalogCount; item++)
    if (founders_only(item)) give_item(item);
}

int Game::worn(WearSlot slot) const {
  return state.room.worn[(int)slot];
}

int Game::fur() const {
  return state.room.fur;
}

int Game::scene() const {
  return state.room.scene;
}

// Called for each new level: tell the user what it put in the shop.
void Game::announce_unlocks(int level) {
  for (int item = 0; item < kCatalogCount; item++)
    if (item_price(item).sold() && item_level(item) == level) emit(EventType::ItemUnlocked, item, kCatalog[item].name);
}

// ------------------------------------------------------------ mystery gifts and loot

// Free things (gifts, loot) are only what could be bought now, or what is never sold: a gift never jumps a gate.
bool Game::free_pick(int item) const {
  if (!room_for_one_more(*this, item) || !giftable(item)) return false;
  if (season_of_item(item) >= 0 && !item_price(item).sold()) return season_item_free(item); // features/seasons.cpp
  return item_unlocked(item) || !item_price(item).sold();
}

// A free entry of the rarity wanted, or -1 if there is none (the gift is a toy).
int Game::pick_unowned_item(uint32_t seed, Rarity wanted) const {
  std::vector<int> choices;
  for (int item = 0; item < kCatalogCount; item++)
    if (free_pick(item) && kCatalog[item].rarity == wanted) choices.push_back(item);
  if (choices.empty()) return -1;
  return choices[seed % choices.size()];
}

// True while there is something left to find: an entry that isn't owned, whatever its gate.
bool Game::anything_to_find() const {
  for (int item = 0; item < kCatalogCount; item++)
    if (room_for_one_more(*this, item) && giftable(item)) return true;
  return false;
}

// `seed` makes the chance the same however often it is asked (a quest is only rewarded once anyway).
void Game::find_gift(int d, uint32_t seed, int chance_percent) {
  DayLog& today = edit_day(d);
  if (today.gifts_found >= balance::kMaxGiftsPerDay) return;
  if (!anything_to_find()) return; // everything is owned: gifts don't turn into coins
  if (day(d).boost == Effect::LuckyCharm) chance_percent += balance::kLuckyCharmGiftPercent; // features/pantry.cpp
  if ((int)(mix(seed) % 100) >= chance_percent) return;
  today.gifts_found++;
  state.room.gifts_waiting++;
  emit(EventType::GiftFound, state.room.gifts_waiting);
}

void Game::open_gift(Time now) {
  tick(now);
  Room& room = state.room;
  if (room.gifts_waiting <= 0) return;
  room.gifts_waiting--;
  uint32_t seed = mix((uint32_t)room.gifts_opened * 7919u + (uint32_t)state.adopted_at);
  room.gifts_opened++;
  int roll = (int)(seed % 100);
  Rarity wanted = roll < balance::kGiftLegendaryPercent                               ? Rarity::Legendary
                  : roll < balance::kGiftLegendaryPercent + balance::kGiftRarePercent ? Rarity::Rare
                                                                                      : Rarity::Common;
  int item = pick_unowned_item(seed >> 8, wanted);
  if (item < 0) { // nothing of that rarity can be given now: a toy, not coins
    emit(EventType::GiftOpened, -1, "A ball of string");
    return;
  }
  give_item(item);
  emit(EventType::GiftOpened, item, kCatalog[item].name);
}

// A beaten boss drops a rare or legendary entry the user hasn't got and could buy now (or is never sold).
void Game::drop_boss_loot(int week, int tier) {
  std::vector<int> choices, legendary;
  for (int item = 0; item < kCatalogCount; item++) {
    if (!free_pick(item) || !has_place(item) || kCatalog[item].rarity == Rarity::Common) continue;
    choices.push_back(item);
    if (kCatalog[item].rarity == Rarity::Legendary) legendary.push_back(item);
  }
  if (tier >= balance::kBossLegendaryTier && !legendary.empty()) choices = legendary; // a strong boss's loot
  if (choices.empty()) return;
  int item = choices[mix((uint32_t)week) % choices.size()];
  give_item(item);
  emit(EventType::BossLoot, item, kCatalog[item].name);
}

} // namespace pet
