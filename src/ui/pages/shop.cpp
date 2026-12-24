// Shop (swipe up from Home): spend coins and stars on the cat.
//
// The wallet at the top, then five tabs: Room (room items), Walls (wallpapers, and scenes: whole other rooms), Cat
// (things to wear and fur colours), Pantry (food, treats, boosts) and Extras (streak freezes, a streak repair, mystery
// boxes, and the expedition routes). Below them the tab's rows, a few at a time: the arrows at the bottom turn the
// page. Each row shows a picture, a line about it, and on the right what a tap does: its price (tap to buy, with Undo),
// what still locks it ("Lv 12", "Bond 5", "Upgrade" for an upgrade whose base isn't owned), "Place" for a thing you own
// that isn't up, or "In room" for one that is (tap to take it down); on the Cat tab "Wear" and "Wearing", for a scene
// "Move" and "Here", for a route "Choose" and "Chosen". Legendary items are never sold: their rows say "Gift only"
// until a gift or a boss brings one, and a season track's items say "Season". Founder items only show for a founder's
// cat. A pantry row has a Use button once you hold one: eat, give the treat or start the boost (food and treats can be
// undone). This week's featured entries (Game::pick_featured) come first in their tab, "Featured this week", and can
// be bought though still locked.
//
// The rows are made once and reused for every tab and page (each row only changes its texts and picture), so the
// shop costs the same few widgets however big the catalogue grows. Pictures come from the memory card.
#include <algorithm>
#include <vector>

#include "ui/page.hpp"

namespace ui {

namespace balance = pet::balance;

static const int kTabsTop = 92, kTabWidth = 66, kTabHeight = 36, kTabGap = 6;
static const int kListTop = 138;
static const int kRowWidth = 330, kRowHeight = 56, kRowGap = 6;
static const int kRowsShown = 4;   // rows on one page of a tab
static const int kPictureBox = 48; // each entry's picture is shown inside a box this big
static const int kPagerTop = kListTop + kRowsShown * (kRowHeight + kRowGap) + 2;

// The shop's tabs: which kinds of catalogue entry each shows. Extras are not catalogue entries: their rows have these
// numbers instead (a catalogue entry is 0 or more).
enum Tab { kTabRoom, kTabWalls, kTabCat, kTabPantry, kTabExtras, kTabCount };
static const char* const kTabNames[kTabCount] = {"Room", "Walls", "Cat", "Pantry", "Extras"};
enum Extra { kNoRow = -1, kFreeze = -2, kRepair = -3, kBoxCoins = -4, kBoxStars = -5 };

// ============================================================ Widgets
static lv_obj_t* s_wallet; // "1197 coins  -  12 stars"
static lv_obj_t* s_tabs[kTabCount];
struct ShopRow {
  lv_obj_t* row;
  lv_obj_t* picture;
  lv_obj_t* name;
  lv_obj_t* detail; // rarity and where it goes
  lv_obj_t* status; // the right-hand text ("300", "Lv 8", "Place", "In room")
  lv_obj_t* use;    // a pantry row's Use button
};
static ShopRow s_rows[kRowsShown];
static lv_obj_t* s_prev;
static lv_obj_t* s_next;
static lv_obj_t* s_page_label; // "2 / 6"

// ============================================================ Page state
static int s_tab = kTabRoom;
static int s_page = 0;
static int s_row_item[kRowsShown] = {kNoRow, kNoRow, kNoRow, kNoRow}; // what each row shows (an entry or an Extra)

static const char* const kSpotNames[pet::kRoomSpots] = {"wall", "wall", "floor", "rug"};
static const char* const kWearNames[pet::kWearSlots] = {"head", "neck", "face"};

static lv_color_t rarity_color(pet::Rarity rarity) {
  if (rarity == pet::Rarity::Legendary) return colors::gold;
  if (rarity == pet::Rarity::Rare) return colors::water;
  return colors::dim;
}

static bool in_tab(const pet::Game& g, int item, int tab) {
  const pet::CatalogEntry& entry = pet::kCatalog[item];
  switch (entry.kind) {
  case pet::Kind::Founder:
    return tab == kTabRoom && g.owns_item(item); // only a founder sees theirs
  case pet::Kind::Wearable:
    return tab == kTabCat && (!pet::founders_only(item) || g.owns_item(item)); // the founder's scarf: founders
  case pet::Kind::Fur:
    return tab == kTabCat;
  case pet::Kind::RoomItem:
    return tab == kTabRoom;
  case pet::Kind::Wallpaper:
  case pet::Kind::Scene:
    return tab == kTabWalls;
  case pet::Kind::Route:
    return tab == kTabExtras;
  default:
    return tab == kTabPantry;
  }
}

// A tab's rows in shop order: this week's featured entries, sold entries by the level that unlocks them, then those
// that are never sold. The Extras tab: a streak repair while one is offered, then freezes and the two boxes.
static std::vector<int> tab_items(const pet::Game& g, int tab) {
  std::vector<int> items;
  if (tab == kTabExtras) {
    if (g.repair_price(now()) > 0) items.push_back(kRepair);
    items.insert(items.end(), {kFreeze, kBoxCoins, kBoxStars});
  }
  // Each entry's place is worked out once, not at every comparison: item_featured() checks the entry's whole gate
  // (trophies, traits...), and the page is refreshed every second while Home, above it, is showing.
  struct Entry {
    int item;
    bool featured, sold;
    int level;
  };
  std::vector<Entry> entries;
  for (int item = 0; item < pet::kCatalogCount; item++)
    if (in_tab(g, item, tab))
      entries.push_back({item, g.item_featured(item), g.item_price(item).sold(), g.item_level(item)});
  std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
    if (a.featured != b.featured) return a.featured;
    if (a.sold != b.sold) return a.sold;
    return a.level < b.level;
  });
  for (const Entry& entry : entries) items.push_back(entry.item);
  return items;
}

static int page_count(int items) {
  return std::max(1, (items + kRowsShown - 1) / kRowsShown);
}

static std::string price_text(pet::Price price) {
  if (price.stars == 0) return format("%d", price.coins);
  if (price.coins == 0) return format("%d star%s", price.stars, price.stars == 1 ? "" : "s");
  return format("%d + %d star%s", price.coins, price.stars, price.stars == 1 ? "" : "s");
}

// ============================================================ Taps

static void tap_item(int item) {
  pet::Game& g = game();
  const pet::CatalogEntry& entry = pet::kCatalog[item];
  if (g.owns_item(item)) {
    g.place_item(item);
    bool on = g.item_in_use(item);
    if (entry.kind == pet::Kind::Route) {
      int type = std::max(0, pet::route_type(item));
      toast(format("%s trips: %s", pet::kActivityTypes[type], on ? entry.name : pet::expedition_theme(type).journey));
    } else if (entry.kind == pet::Kind::Wearable)
      toast(format(on ? "The cat is wearing the %s" : "%s taken off", entry.name));
    else if (entry.kind == pet::Kind::Fur)
      toast(on ? format("%s on", entry.name) : std::string("Back to the cat's own coat"));
    else if (entry.kind == pet::Kind::Scene)
      toast(on ? format("Moved to the %s", entry.name) : std::string("Back home to the first room"));
    else
      toast(format(on ? "%s put up in the room" : "%s put away", entry.name));
    return;
  }
  if (g.buy_item(item, now())) {
    toast_undo(format("Bought: %s", entry.name), [item] { game().undo_buy(item, now()); });
    return;
  }
  // It couldn't be bought: say why.
  pet::Price price = g.item_price(item);
  if (!price.sold())
    toast(entry.kind == pet::Kind::Founder ? "Only for founders' cats"
          : g.season_of_item(item) >= 0 ? format("From the %s season track", pet::season_name(g.season_of_item(item)))
                                        : std::string("Only found in gifts and boss loot"));
  else if (!g.item_buyable(item))
    toast(needs_text(g.item_missing(item), false));
  else if (g.state.wallet.coins < price.coins)
    toast(format("%d more coins needed", price.coins - g.state.wallet.coins));
  else
    toast(format("%d more stars needed", price.stars - g.state.wallet.stars));
}

static void tap_extra(int extra) {
  pet::Game& g = game();
  pet::Time t = now();
  switch (extra) {
  case kFreeze: {
    int price = g.freeze_price(t);
    if (g.buy_freeze(t))
      toast_undo(format("Streak freeze bought - %d held", g.state.streaks.freezes),
                 [] { game().undo_buy_freeze(now()); });
    else if (g.level() < balance::kFreezeLevel)
      toast(format("Unlocks at level %d", balance::kFreezeLevel));
    else if (price == 0)
      toast(g.state.streaks.freezes >= balance::kMaxFreezes ? "You hold as many as you can"
                                                            : "No more this month - the price drops on the 1st");
    else
      toast(format("%d more coins needed", price - g.state.wallet.coins));
    return;
  }
  case kRepair: {
    int price = g.repair_price(t);
    if (g.repair_streak(t))
      toast_undo(format("Streak repaired: %d days", g.state.streaks.overall), [] { game().undo_repair(now()); });
    else if (price > 0)
      toast(format("%d more stars needed", price - g.state.wallet.stars));
    return;
  }
  case kBoxCoins:
  case kBoxStars: {
    bool stars = extra == kBoxStars;
    pet::Price price = stars ? balance::kBoxPriceStars : balance::kBoxPriceCoins;
    if (g.buy_box(stars, t) >= 0) return; // the box opens with its own celebration (no undo: it has been seen)
    if (g.level() < balance::kBoxLevel)
      toast(format("Unlocks at level %d", balance::kBoxLevel));
    else if (!g.box_for_sale())
      toast("Nothing left to put in a box");
    else if (stars)
      toast(format("%d more stars needed", price.stars - g.state.wallet.stars));
    else
      toast(format("%d more coins needed", price.coins - g.state.wallet.coins));
    return;
  }
  default:
    return;
  }
}

static void tap_row(int row) {
  int shown = s_row_item[row];
  if (shown >= 0)
    tap_item(shown);
  else
    tap_extra(shown);
}

static void tap_use(int row) {
  int item = s_row_item[row];
  if (item < 0) return;
  pet::Game& g = game();
  std::string why = g.why_not_use(item, now());
  if (!why.empty()) {
    toast(why);
    return;
  }
  g.use_item(item, now());
  const pet::CatalogEntry& entry = pet::kCatalog[item];
  bool can_undo = entry.effect != pet::Effect::Feast && entry.kind != pet::Kind::Boost;
  std::string text = format(entry.kind == pet::Kind::Boost ? "%s: on all day" : "%s: the cat loved it", entry.name);
  if (can_undo)
    toast_undo(text, [item] { game().undo_use(item, now()); });
  else
    toast(text);
}

// Used by the Cat page's pantry button.
void shop_show_pantry() {
  s_tab = kTabPantry;
  s_page = 0;
  go_to(shop_page);
}

static void pick_tab(int tab) {
  s_tab = tab;
  s_page = 0;
}

static void turn_page(int by) {
  int pages = page_count((int)tab_items(game(), s_tab).size());
  s_page = std::clamp(s_page + by, 0, pages - 1);
}

// ============================================================ Build

static ShopRow make_row(lv_obj_t* parent, int index) {
  ShopRow r;
  r.row = button(parent, "", colors::dim, kRowWidth, kRowHeight);
  lv_obj_set_style_radius(r.row, 16, 0);
  lv_obj_align(r.row, LV_ALIGN_TOP_MID, 0, kListTop + index * (kRowHeight + kRowGap));
  show(button_label(r.row), false);
  // The picture in a fixed box: a rug is much wider than the box, so only its middle (its pattern) shows.
  lv_obj_t* frame = lv_obj_create(r.row);
  lv_obj_remove_style_all(frame);
  lv_obj_set_size(frame, kPictureBox, kPictureBox);
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(frame, LV_ALIGN_LEFT_MID, 12, 0);
  r.picture = sprite(frame, item_sprite(0), 1);
  lv_obj_remove_flag(r.picture, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_center(r.picture);
  r.name = label(r.row, &lv_font_montserrat_16, colors::text);
  lv_obj_align(r.name, LV_ALIGN_LEFT_MID, 74, -10);
  r.detail = label(r.row, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(r.detail, LV_ALIGN_LEFT_MID, 74, 11);
  r.status = label(r.row, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(r.status, LV_ALIGN_RIGHT_MID, -18, 0);
  r.use = button(r.row, "Use", colors::vitamins, 60, 34);
  lv_obj_align(r.use, LV_ALIGN_RIGHT_MID, -10, 0);
  on_click(r.use, [index] { tap_use(index); });
  show(r.use, false);
  on_click(r.row, [index] { tap_row(index); });
  show(r.row, false);
  return r;
}

static void create(lv_obj_t* tile) {
  page_title(tile, "Shop");
  s_wallet = label(tile, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(s_wallet, LV_ALIGN_TOP_MID, 0, 66);

  for (int tab = 0; tab < kTabCount; tab++) {
    s_tabs[tab] = button(tile, kTabNames[tab], colors::gold, kTabWidth, kTabHeight);
    int x = (2 * tab - (kTabCount - 1)) * (kTabWidth + kTabGap) / 2;
    lv_obj_align(s_tabs[tab], LV_ALIGN_TOP_MID, x, kTabsTop);
    on_click(s_tabs[tab], [tab] { pick_tab(tab); });
  }
  for (int row = 0; row < kRowsShown; row++) s_rows[row] = make_row(tile, row);

  s_prev = button(tile, LV_SYMBOL_LEFT, colors::pink, 56, 36);
  lv_obj_align(s_prev, LV_ALIGN_TOP_MID, -80, kPagerTop);
  on_click(s_prev, [] { turn_page(-1); });
  s_next = button(tile, LV_SYMBOL_RIGHT, colors::pink, 56, 36);
  lv_obj_align(s_next, LV_ALIGN_TOP_MID, 80, kPagerTop);
  on_click(s_next, [] { turn_page(1); });
  s_page_label = label(tile, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_page_label, LV_ALIGN_TOP_MID, 0, kPagerTop + 9);
}

// ============================================================ Refresh

// Where the status sits: left of the Use button when it shows.
static void place_status(ShopRow& r, bool use_shown) {
  show(r.use, use_shown);
  lv_obj_align(r.status, LV_ALIGN_RIGHT_MID, use_shown ? -80 : -18, 0);
}

// What a pantry entry does, for its row.
static const char* effect_text(pet::Effect effect) {
  switch (effect) {
  case pet::Effect::Kibble:
    return "daily meal";
  case pet::Effect::FishDinner:
    return "+mood";
  case pet::Effect::Feast:
    return "+mood +damage";
  case pet::Effect::Catnip:
  case pet::Effect::Yarn:
    return "+bond";
  case pet::Effect::Sardine:
    return "+mood";
  case pet::Effect::FocusTea:
    return "+focus XP";
  case pet::Effect::BossBait:
    return "+boss damage";
  case pet::Effect::LuckyCharm:
    return "+gift chance";
  default:
    return "";
  }
}

// Where an entry goes, for its row: "wall", "rug", "wallpaper", "head", "coat"...
static std::string where_text(const pet::CatalogEntry& entry, int item) {
  switch (entry.kind) {
  case pet::Kind::Route:
    return format("%s trips", pet::kActivityTypes[std::max(0, pet::route_type(item))]);
  case pet::Kind::Wallpaper:
    return "wallpaper";
  case pet::Kind::Wearable:
    return kWearNames[(int)entry.wear];
  case pet::Kind::Fur:
    return "coat";
  case pet::Kind::Scene:
    return "whole room";
  default:
    return kSpotNames[(int)entry.spot];
  }
}

static void set_status(ShopRow& r, const std::string& text, lv_color_t color) {
  set_text(r.status, "%s", text.c_str());
  set_text_color(r.status, color);
}

static void refresh_extra(const pet::Game& g, ShopRow& r, int extra) {
  pet::Time t = now();
  set_border_color(r.row, colors::dim);
  place_status(r, false);
  set_text_color(r.detail, colors::dim);
  switch (extra) {
  case kFreeze: {
    set_text(r.name, "Streak freeze");
    set_text(r.detail, "Saves a streak - %d held", g.state.streaks.freezes);
    int price = g.freeze_price(t);
    if (g.level() < balance::kFreezeLevel)
      set_status(r, format("Lv %d", balance::kFreezeLevel), colors::dim);
    else if (price == 0)
      set_status(r, g.state.streaks.freezes >= balance::kMaxFreezes ? "Full" : "Sold out", colors::dim);
    else
      set_status(r, format("%d", price), g.state.wallet.coins >= price ? colors::gold : colors::alert);
    return;
  }
  case kRepair: {
    int price = g.repair_price(t);
    set_text(r.name, "Streak repair");
    set_text(r.detail, "%d days, today only", g.state.streaks.lost);
    set_border_color(r.row, colors::gold);
    set_status(r, format("%d stars", price), g.state.wallet.stars >= price ? colors::gold : colors::alert);
    return;
  }
  default: {
    bool stars = extra == kBoxStars;
    pet::Price price = stars ? balance::kBoxPriceStars : balance::kBoxPriceCoins;
    set_text(r.name, stars ? "Star box" : "Mystery box");
    set_text(r.detail, "A thing you don't have");
    if (g.level() < balance::kBoxLevel)
      set_status(r, format("Lv %d", balance::kBoxLevel), colors::dim);
    else if (!g.box_for_sale())
      set_status(r, "Sold out", colors::dim);
    else
      set_status(r, price_text(price), g.can_afford(price) ? colors::gold : colors::alert);
    return;
  }
  }
}

static const char* extra_sprite(int extra) {
  if (extra == kFreeze) return "icon_flame_1";
  if (extra == kRepair) return "icon_flame_3";
  return "icon_gift";
}

static void refresh_row(const pet::Game& g, ShopRow& r, int item) {
  const pet::CatalogEntry& entry = pet::kCatalog[item];
  set_text(r.name, "%s", entry.name);
  bool consumable = pet::is_consumable(entry.kind);
  bool on_cat = entry.kind == pet::Kind::Wearable || entry.kind == pet::Kind::Fur;
  if (consumable)
    set_text(r.detail, "%d held - %s", g.owned_count(item), effect_text(entry.effect));
  else if (g.item_featured(item))
    set_text(r.detail, "Featured this week");
  else
    set_text(r.detail, "%s - %s", pet::rarity_name(entry.rarity), where_text(entry, item).c_str());
  set_text_color(r.detail, g.item_featured(item) ? colors::gold : rarity_color(entry.rarity));
  bool in_room = g.item_in_use(item);
  set_border_color(r.row, in_room ? colors::vitamins : rarity_color(entry.rarity));
  place_status(r, consumable && g.owns_item(item));
  pet::Price price = g.item_price(item);
  if (consumable) {
    if (!g.item_unlocked(item))
      set_status(r, needs_text(g.item_missing(item), true), colors::dim);
    else if (g.owned_count(item) >= entry.stack)
      set_status(r, "Full", colors::dim);
    else
      set_status(r, price_text(price), g.can_afford(price) ? colors::gold : colors::alert);
    return;
  }
  if (g.owns_item(item)) {
    bool scene = entry.kind == pet::Kind::Scene, route = entry.kind == pet::Kind::Route;
    const char* on = on_cat ? "Wearing" : scene ? "Here" : route ? "Chosen" : "In room";
    const char* off = on_cat ? "Wear" : scene ? "Move" : route ? "Choose" : "Place";
    set_text(r.status, "%s", in_room ? on : off);
    set_text_color(r.status, in_room ? colors::vitamins : colors::pink);
  } else if (!price.sold()) {
    set_text(r.status, entry.kind == pet::Kind::Founder ? "Founders"
                       : g.season_of_item(item) >= 0    ? "Season"
                                                        : "Gift only");
    set_text_color(r.status, colors::dim);
  } else if (!g.item_buyable(item)) {
    set_text(r.status, "%s", needs_text(g.item_missing(item), true).c_str());
    set_text_color(r.status, colors::dim);
  } else {
    set_text(r.status, "%s", price_text(price).c_str());
    set_text_color(r.status, g.can_afford(price) ? colors::gold : colors::alert);
  }
}

static void refresh() {
  pet::Game& g = game();
  const pet::Wallet& wallet = g.state.wallet;
  set_text(s_wallet, "%d coin%s  -  %d star%s", wallet.coins, wallet.coins == 1 ? "" : "s", wallet.stars,
           wallet.stars == 1 ? "" : "s");
  set_text_color(s_wallet, wallet.coins < 0 ? colors::alert : colors::gold); // owed after an undo: the shop waits
  for (int tab = 0; tab < kTabCount; tab++)
    button_fill(s_tabs[tab], tab == s_tab ? colors::gold : colors::panel, tab == s_tab ? colors::ink : colors::gold);

  std::vector<int> items = tab_items(g, s_tab);
  int pages = page_count((int)items.size());
  s_page = std::min(s_page, pages - 1);
  for (int row = 0; row < kRowsShown; row++) {
    size_t at = (size_t)(s_page * kRowsShown + row);
    int item = at < items.size() ? items[at] : (int)kNoRow;
    ShopRow& r = s_rows[row];
    show(r.row, item != kNoRow);
    if (item == kNoRow) {
      s_row_item[row] = kNoRow;
      continue;
    }
    if (item != s_row_item[row]) {
      s_row_item[row] = item;
      set_sprite(r.picture, item >= 0 ? item_sprite(item) : std::string(extra_sprite(item)));
      lv_obj_set_size(r.picture, LV_SIZE_CONTENT, LV_SIZE_CONTENT); // pictures differ in size
    }
    if (item >= 0)
      refresh_row(g, r, item);
    else
      refresh_extra(g, r, item);
  }
  show(s_prev, s_page > 0);
  show(s_next, s_page < pages - 1);
  show(s_page_label, pages > 1);
  set_text(s_page_label, "%d / %d", s_page + 1, pages);
}

const Page shop_page = {
    .name = "Shop",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
