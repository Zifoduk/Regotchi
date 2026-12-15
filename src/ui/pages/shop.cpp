// Shop (swipe up from Home): spend coins on things for the cat's room.
//
// A scrolling list of every room item, with your coins above it. Each row shows the item, its rarity and where it
// goes, and on the right what a tap does: its price (tap to buy, with Undo), the level that unlocks it, "Place"
// for an item you own that isn't in the room, or "In room" for one that is (tap to put it away).
// Legendary items are never sold: their rows say "Gift only" until a mystery gift or a boss brings one.
#include <vector>

#include "ui/page.hpp"

namespace ui {

static const int kListTop = 100, kListHeight = 268; // the scrolling area, between the coins and the hint
static const int kRowWidth = 330, kRowHeight = 56;
static const int kPictureBox = 48; // each item's picture is shown inside a box this big

// ============================================================ Widgets
static lv_obj_t* s_coins;               // "1197 coins"
static std::vector<lv_obj_t*> s_status; // per item: the right-hand text ("300", "Lv 8", "Place", "In room")
static std::vector<lv_obj_t*> s_rows;   // per item: the row (its outline turns green while the item is in the room)

static const char* const kSpotNames[pet::kRoomSpots] = {"wall", "wall", "floor", "rug"};

static lv_color_t rarity_color(pet::Rarity rarity) {
  if (rarity == pet::Rarity::Legendary) return colors::gold;
  if (rarity == pet::Rarity::Rare) return colors::water;
  return colors::dim;
}

// ============================================================ Taps

static void tap_item(int item) {
  pet::Game& g = game();
  const char* name = pet::kRoomItems[item].name;
  if (g.owns_item(item)) {
    g.place_item(item);
    bool placed = g.placed_item(pet::kRoomItems[item].spot) == item;
    toast(format(placed ? "%s placed in the room" : "%s put away", name));
    return;
  }
  if (g.buy_item(item, now())) {
    toast_undo(format("Bought: %s", name), [item] { game().undo_buy(item, now()); });
    return;
  }
  // It couldn't be bought: say why.
  if (g.item_price(item) == 0)
    toast("Only found in gifts and boss loot");
  else if (!g.item_unlocked(item))
    toast(format("Unlocks at level %d", g.item_level(item)));
  else
    toast(format("%d more coins needed", g.item_price(item) - g.state.coins));
}

// ============================================================ Build

static lv_obj_t* item_row(lv_obj_t* list, int item) {
  const pet::RoomItem& info = pet::kRoomItems[item];
  lv_obj_t* row = button(list, "", rarity_color(info.rarity), kRowWidth, kRowHeight);
  lv_obj_set_style_radius(row, 16, 0);
  show(button_label(row), false);
  // The picture in a fixed box: a rug is much wider than the box, so only its middle (its pattern) shows.
  lv_obj_t* frame = lv_obj_create(row);
  lv_obj_remove_style_all(frame);
  lv_obj_set_size(frame, kPictureBox, kPictureBox);
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(frame, LV_ALIGN_LEFT_MID, 12, 0);
  lv_obj_t* picture = sprite(frame, item_sprite(item), 1);
  lv_obj_remove_flag(picture, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_center(picture);
  lv_obj_t* name = label(row, &lv_font_montserrat_16, colors::text, info.name);
  lv_obj_align(name, LV_ALIGN_LEFT_MID, 74, -10);
  lv_obj_t* detail = label(row, &lv_font_montserrat_14, rarity_color(info.rarity));
  set_text(detail, "%s - %s", pet::rarity_name(info.rarity), kSpotNames[(int)info.spot]);
  lv_obj_align(detail, LV_ALIGN_LEFT_MID, 74, 11);
  lv_obj_t* status = label(row, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(status, LV_ALIGN_RIGHT_MID, -18, 0);
  s_status.push_back(status);
  on_click(row, [item] { tap_item(item); });
  return row;
}

static void create(lv_obj_t* tile) {
  page_title(tile, "Shop");
  s_coins = label(tile, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(s_coins, LV_ALIGN_TOP_MID, 0, 70);

  // A vertical list that scrolls up and down. Swipe down above or below it to go back to Home.
  lv_obj_t* list = lv_obj_create(tile);
  lv_obj_remove_style_all(list);
  lv_obj_set_size(list, kRowWidth + 10, kListHeight);
  lv_obj_align(list, LV_ALIGN_TOP_MID, 0, kListTop);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(list, 8, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  for (int item = 0; item < pet::kRoomItemCount; item++) s_rows.push_back(item_row(list, item));

  lv_obj_t* hint = label(tile, &lv_font_montserrat_14, colors::pink, "Tap an item you own to place it");
  lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, kListTop + kListHeight + 8);
}

// ============================================================ Refresh

static void refresh() {
  pet::Game& g = game();
  set_text(s_coins, "%d coin%s", g.state.coins, g.state.coins == 1 ? "" : "s");
  for (int item = 0; item < pet::kRoomItemCount; item++) {
    lv_obj_t* status = s_status[item];
    bool in_room = g.placed_item(pet::kRoomItems[item].spot) == item;
    set_border_color(s_rows[item], in_room ? colors::vitamins : rarity_color(pet::kRoomItems[item].rarity));
    if (g.owns_item(item)) {
      set_text(status, in_room ? "In room" : "Place");
      set_text_color(status, in_room ? colors::vitamins : colors::pink);
    } else if (g.item_price(item) == 0) {
      set_text(status, "Gift only");
      set_text_color(status, colors::dim);
    } else if (!g.item_unlocked(item)) {
      set_text(status, "Lv %d", g.item_level(item));
      set_text_color(status, colors::dim);
    } else {
      set_text(status, "%d", g.item_price(item));
      set_text_color(status, g.state.coins >= g.item_price(item) ? colors::gold : colors::alert);
    }
  }
}

const Page shop_page = {
    .name = "Shop",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
