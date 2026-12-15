// The cat's room: the shop, level unlocks, mystery gifts and boss loot. This is where coins get spent.
//
//  - The room on Home has a few spots (two on the wall, one on the floor, a rug); each holds one item.
//  - The shop sells common and rare items for coins. Each is unlocked by a level (balance::kItemPrices).
//  - Legendary items are never sold: they only come in mystery gifts or as loot from a beaten weekly boss.
//  - Mystery gift: a quest done has a chance of the cat finding a wrapped present (a Perfect Day always brings
//    one), at most balance::kMaxGiftsPerDay a day. It waits on the floor until tapped, then holds an item the user
//    hasn't got yet, or coins once they have them all.
//
// Gifts follow quests and Perfect Days, which an undo never takes back, so a gift never needs taking back either.
// What a gift holds is only picked when it is opened, so there is nothing to re-roll.
#include <string>
#include <vector>

#include "game/game.hpp"

namespace pet {

const RoomItem kRoomItems[] = {
    {"rug_round", "Round rug", RoomSpot::Rug, Rarity::Common},
    {"plant", "Potted plant", RoomSpot::Floor, Rarity::Common},
    {"fish_picture", "Fish picture", RoomSpot::WallLeft, Rarity::Common},
    {"clock", "Wall clock", RoomSpot::WallRight, Rarity::Common},
    {"scratch_post", "Scratching post", RoomSpot::Floor, Rarity::Rare},
    {"rug_star", "Star rug", RoomSpot::Rug, Rarity::Rare},
    {"moon_poster", "Moon poster", RoomSpot::WallLeft, Rarity::Rare},
    {"fish_bowl", "Fish bowl", RoomSpot::Floor, Rarity::Rare},
    {"bunting", "Bunting", RoomSpot::WallRight, Rarity::Rare},
    {"golden_fish", "Golden fish", RoomSpot::WallRight, Rarity::Legendary},
    {"rug_royal", "Royal rug", RoomSpot::Rug, Rarity::Legendary},
    {"rainbow_lamp", "Rainbow lamp", RoomSpot::Floor, Rarity::Legendary},
};
const int kRoomItemCount = (int)(sizeof(kRoomItems) / sizeof(kRoomItems[0]));
static_assert(sizeof(kRoomItems) / sizeof(kRoomItems[0]) ==
                  sizeof(balance::kItemPrices) / sizeof(balance::kItemPrices[0]),
              "every room item needs a line in balance::kItemPrices");
static_assert(sizeof(kRoomItems) / sizeof(kRoomItems[0]) <= 32, "Room::owned holds 32 items");

const char* rarity_name(Rarity rarity) {
  static const char* const kNames[] = {"Common", "Rare", "Legendary"};
  return kNames[(int)rarity];
}

static bool valid_item(int item) {
  return item >= 0 && item < kRoomItemCount;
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
  return valid_item(item) && bit_is_set(state.room.owned, item);
}

int Game::item_price(int item) const {
  return valid_item(item) ? balance::kItemPrices[item].coins : 0;
}

int Game::item_level(int item) const {
  return valid_item(item) ? balance::kItemPrices[item].level : 0;
}

bool Game::item_unlocked(int item) const {
  return item_price(item) > 0 && state.level >= item_level(item);
}

int Game::placed_item(RoomSpot spot) const {
  return state.room.placed[(int)spot];
}

int Game::next_unlock() const {
  int next = -1;
  for (int item = 0; item < kRoomItemCount; item++) {
    if (item_price(item) == 0 || item_unlocked(item)) continue;
    if (next < 0 || item_level(item) < item_level(next)) next = item;
  }
  return next;
}

// ------------------------------------------------------------ the shop

bool Game::buy_item(int item, Time now) {
  tick(now);
  if (!item_unlocked(item) || owns_item(item) || state.coins < item_price(item)) return false;
  state.coins -= item_price(item);
  give_item(item);
  emit(EventType::ItemBought, item, kRoomItems[item].name);
  return true;
}

// Exactly undoes buy_item(): buying only fills an empty spot, so emptying it again puts the room back as it was.
void Game::undo_buy(int item, Time now) {
  tick(now);
  if (!owns_item(item) || item_price(item) == 0) return;
  state.coins += item_price(item);
  state.room.owned &= ~(1u << item);
  int& spot = state.room.placed[(int)kRoomItems[item].spot];
  if (spot == item) spot = -1;
  needs_save = true;
}

void Game::place_item(int item) {
  if (!owns_item(item)) return;
  int& spot = state.room.placed[(int)kRoomItems[item].spot];
  spot = spot == item ? -1 : item;
  needs_save = true;
}

void Game::give_item(int item) {
  set_bit(state.room.owned, item);
  int& spot = state.room.placed[(int)kRoomItems[item].spot];
  if (spot < 0) spot = item;
  needs_save = true;
}

// Called for each new level: tell the user what it put in the shop.
void Game::announce_unlocks(int level) {
  for (int item = 0; item < kRoomItemCount; item++)
    if (item_price(item) > 0 && item_level(item) == level) emit(EventType::ItemUnlocked, item, kRoomItems[item].name);
}

// ------------------------------------------------------------ mystery gifts and loot

// An item the user hasn't got, of the rarity wanted if there is one left, otherwise of any rarity.
int Game::pick_unowned_item(uint32_t seed, Rarity wanted) const {
  std::vector<int> choices, fallback;
  for (int item = 0; item < kRoomItemCount; item++) {
    if (owns_item(item)) continue;
    fallback.push_back(item);
    if (kRoomItems[item].rarity == wanted) choices.push_back(item);
  }
  if (choices.empty()) choices = fallback;
  if (choices.empty()) return -1;
  return choices[seed % choices.size()];
}

// `seed` makes the chance the same however often it is asked (a quest is only rewarded once anyway).
void Game::find_gift(int d, uint32_t seed, int chance_percent) {
  DayLog& today = edit_day(d);
  if (today.gifts_found >= balance::kMaxGiftsPerDay) return;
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
  if (item < 0) { // they have everything already
    give_reward(day_of(now), {0, balance::kGiftCoins, 0});
    emit(EventType::GiftOpened, -1, std::to_string(balance::kGiftCoins) + " coins");
    return;
  }
  give_item(item);
  emit(EventType::GiftOpened, item, kRoomItems[item].name);
}

// A beaten boss drops a rare or legendary item the user hasn't got, if there is one left.
void Game::drop_boss_loot(int week) {
  std::vector<int> choices;
  for (int item = 0; item < kRoomItemCount; item++)
    if (!owns_item(item) && kRoomItems[item].rarity != Rarity::Common) choices.push_back(item);
  if (choices.empty()) return;
  int item = choices[mix((uint32_t)week) % choices.size()];
  give_item(item);
  emit(EventType::BossLoot, item, kRoomItems[item].name);
}

} // namespace pet
