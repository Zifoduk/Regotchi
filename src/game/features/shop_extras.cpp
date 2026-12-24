// The shop's extras (Overhaul_plan.md, section 5.1): things to spend on that never run out.
//
//  - Streak freezes for sale: 150, 300, then 600 coins in a month (the price drops back on the 1st); still at most
//    balance::kMaxFreezes held.
//  - Quest rerolls: swap one of today's quests (not a done one) for the next of its level in the day's order: 20,
//    40, 80 coins.
//  - Streak repair: the day after an overall streak was lost, buy it back for stars (5, plus 1 for every 10 days of
//    it). Once a month.
//  - Mystery boxes: 150 coins or 10 stars for a random catalogue entry you could buy now (or one never sold), with
//    better odds of a rare or legendary one than a gift. Not sold once there is nothing left to put in one.
//
// Each can be undone straight after (the Undo toast), except the box: what it held has been seen.
#include <vector>

#include "game/game.hpp"

namespace pet {

// The price of the next one, from a list of rising prices; 0 once they are all bought.
static int price_at(const int* prices, int n, int bought) {
  return bought < n ? prices[bought] : 0;
}

// ------------------------------------------------------------ streak freezes

// The freezes bought this month (a new month starts again from the first price).
static int bought_this_month(const State& state, int d) {
  return state.streaks.freeze_month == month_of_day(d) ? state.streaks.freezes_bought : 0;
}

int Game::freeze_price(Time now) const {
  if (level() < balance::kFreezeLevel || state.streaks.freezes >= balance::kMaxFreezes) return 0;
  constexpr int n = (int)(sizeof(balance::kFreezePrices) / sizeof(balance::kFreezePrices[0]));
  return price_at(balance::kFreezePrices, n, bought_this_month(state, day_of(now)));
}

bool Game::buy_freeze(Time now) {
  tick(now);
  int price = freeze_price(now);
  if (price == 0 || state.wallet.coins < price) return false;
  int d = day_of(now);
  Streaks& k = state.streaks;
  k.freezes_bought = bought_this_month(state, d) + 1;
  k.freeze_month = month_of_day(d);
  k.freezes++;
  state.wallet.coins -= price;
  emit(EventType::FreezeBought, k.freezes);
  needs_save = true;
  return true;
}

void Game::undo_buy_freeze(Time now) {
  tick(now);
  Streaks& k = state.streaks;
  int d = day_of(now);
  if (bought_this_month(state, d) == 0 || k.freezes == 0) return;
  k.freezes_bought--;
  k.freezes--;
  state.wallet.coins += balance::kFreezePrices[k.freezes_bought];
  needs_save = true;
}

// ------------------------------------------------------------ quest rerolls

int Game::reroll_price(Time now) const {
  if (level() < balance::kRerollLevel) return 0;
  constexpr int n = (int)(sizeof(balance::kRerollPrices) / sizeof(balance::kRerollPrices[0]));
  return price_at(balance::kRerollPrices, n, day(day_of(now)).rerolls);
}

// The quest a reroll brings: the next kind in the day's order that isn't one of today's and isn't done already
// (a done one would pay straight away). -1 if none is left.
int Game::next_quest(int d, int slot) const {
  std::vector<int> today = quest_kinds(d);
  for (int kind : quest_order(d, slot)) { // one of the same level: easy, medium or hard
    bool shown = false;
    for (int k : today) shown |= k == kind;
    if (!shown && !quest_kind_done(kind, d)) return kind;
  }
  return -1;
}

bool Game::reroll_quest(int slot, Time now) {
  tick(now);
  int d = day_of(now);
  int price = reroll_price(now);
  std::vector<int> kinds = quest_kinds(d);
  if (price == 0 || state.wallet.coins < price || slot < 0 || slot >= (int)kinds.size()) return false;
  if (bit_is_set(day(d).quests_done, slot)) return false; // a done quest has paid: it stays
  int kind = next_quest(d, slot);
  if (kind < 0) return false;
  DayLog& today = edit_day(d);
  last_reroll_ = {d, slot, today.quest_swap[slot]};
  today.quest_swap[slot] = kind;
  today.rerolls++;
  state.wallet.coins -= price;
  emit(EventType::QuestRerolled, slot, quest_text(kind));
  needs_save = true;
  return true;
}

// Undoes the last reroll, straight after it (the Undo toast): the quest it swapped comes back.
void Game::undo_reroll(int slot, Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& today = edit_day(d);
  if (last_reroll_.day != d || last_reroll_.slot != slot || today.rerolls == 0) return;
  if (bit_is_set(today.quests_done, slot)) return; // done since: it has paid
  today.rerolls--;
  state.wallet.coins += balance::kRerollPrices[today.rerolls];
  today.quest_swap[slot] = last_reroll_.before;
  last_reroll_ = {};
  needs_save = true;
}

// ------------------------------------------------------------ streak repair

int Game::repair_price(Time now) const {
  const Streaks& k = state.streaks;
  int d = day_of(now);
  if (k.lost <= 0 || k.lost_day != d || k.repair_month == month_of_day(d)) return 0;
  return balance::kRepairStars + k.lost / balance::kRepairStarsPerDays;
}

bool Game::repair_streak(Time now) {
  tick(now);
  int price = repair_price(now);
  if (price == 0 || state.wallet.stars < price) return false;
  Streaks& k = state.streaks;
  state.wallet.stars -= price;
  k.overall += k.lost; // today may have started a new streak already: the old one carries on under it
  k.best_overall = std::max(k.best_overall, k.overall);
  k.repair_month = month_of_day(day_of(now));
  emit(EventType::StreakRepaired, k.overall);
  needs_save = true;
  return true;
}

void Game::undo_repair(Time now) {
  tick(now);
  Streaks& k = state.streaks;
  int d = day_of(now);
  if (k.repair_month != month_of_day(d) || k.lost_day != d || k.overall < k.lost) return;
  k.overall -= k.lost;
  k.repair_month = -1;
  state.wallet.stars += balance::kRepairStars + k.lost / balance::kRepairStarsPerDays;
  needs_save = true;
}

// ------------------------------------------------------------ mystery boxes

// What a box can hold: a room item or wallpaper you could buy now, or one never sold (consumables are for gifts).
std::vector<int> Game::box_pool(Rarity wanted, bool any_rarity) const {
  std::vector<int> pool;
  for (int item = 0; item < kCatalogCount; item++) {
    Kind kind = kCatalog[item].kind;
    if (kind != Kind::RoomItem && kind != Kind::Wallpaper) continue;
    if (!free_pick(item)) continue;
    if (any_rarity || kCatalog[item].rarity == wanted) pool.push_back(item);
  }
  return pool;
}

bool Game::box_for_sale() const {
  return level() >= balance::kBoxLevel && !box_pool(Rarity::Common, true).empty();
}

int Game::buy_box(bool with_stars, Time now) {
  tick(now);
  Price price = with_stars ? balance::kBoxPriceStars : balance::kBoxPriceCoins;
  if (!box_for_sale() || !can_afford(price)) return -1;
  // The rarity first, then an entry of it; if there is none of that rarity, any entry left.
  Room& room = state.room;
  uint32_t seed =
      (uint32_t)room.gifts_opened * 2246822519u + (uint32_t)state.wallet.xp_total * 3266489917u + (uint32_t)now;
  seed ^= seed >> 15;
  seed *= 0x2c1b3c6du;
  seed ^= seed >> 12;
  int roll = (int)(seed % 100);
  Rarity wanted = roll < balance::kBoxLegendaryPercent                              ? Rarity::Legendary
                  : roll < balance::kBoxLegendaryPercent + balance::kBoxRarePercent ? Rarity::Rare
                                                                                    : Rarity::Common;
  std::vector<int> pool = box_pool(wanted, false);
  if (pool.empty()) pool = box_pool(wanted, true);
  int item = pool[(seed >> 8) % pool.size()];
  state.wallet.coins -= price.coins;
  state.wallet.stars -= price.stars;
  give_item(item);
  emit(EventType::BoxOpened, item, kCatalog[item].name);
  return item;
}

} // namespace pet
