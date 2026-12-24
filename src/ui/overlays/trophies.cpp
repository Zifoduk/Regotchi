// Trophies (opened from Progress): the cabinet, one shelf per screen (Expeditions, Focus, Activity...), the arrows
// go from shelf to shelf. A won trophy shows in its tier's colour with a tick; one not won yet is grey, with how far
// it has got ("312/500"). Tap one to read how to win it. "Back" goes back to Progress.
#include "ui/page.hpp"

namespace ui {

static const int kRows = 12; // the longest shelf

// ============================================================ Widgets
static lv_obj_t* s_shelf; // the shelf's name
static lv_obj_t* s_count; // "12 of 80 won"
static lv_obj_t* s_rows[kRows];

// ============================================================ Page state
static int s_shelf_shown = 0;
static int s_row_trophy[kRows]; // the trophy on each row, -1 = none

static lv_color_t tier_color(pet::TrophyTier tier) {
  switch (tier) {
  case pet::TrophyTier::Bronze:
    return colors::activity;
  case pet::TrophyTier::Silver:
    return colors::text;
  case pet::TrophyTier::Gold:
    return colors::gold;
  case pet::TrophyTier::Platinum:
    return colors::water;
  }
  return colors::text;
}

static const char* tier_name(pet::TrophyTier tier) {
  static const char* const kNames[] = {"Bronze", "Silver", "Gold", "Platinum"};
  return kNames[(int)tier];
}

static void turn_shelf(int step) {
  s_shelf_shown = (s_shelf_shown + step + pet::kTrophyShelves) % pet::kTrophyShelves;
  sound("tap");
  update();
}

static void create(lv_obj_t* layer) {
  s_shelf = label(layer, &lv_font_montserrat_28, colors::pink);
  lv_obj_align(s_shelf, LV_ALIGN_TOP_MID, 0, 30);
  s_count = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_count, LV_ALIGN_TOP_MID, 0, 68);
  for (int i = 0; i < kRows; i++) {
    s_rows[i] = label(layer, &lv_font_montserrat_16, colors::dim);
    lv_obj_align(s_rows[i], LV_ALIGN_TOP_MID, 0, 94 + i * 24);
    lv_obj_add_flag(s_rows[i], LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(s_rows[i], 4);
    on_click(s_rows[i], [i] {
      int trophy = s_row_trophy[i];
      if (trophy < 0) return;
      pet::TrophyInfo t = pet::trophy_info(trophy);
      toast(format("%s (%s): %s", t.name, tier_name(t.tier), t.how));
    });
  }
  lv_obj_t* left = button(layer, LV_SYMBOL_LEFT, colors::pink, 44, 60);
  lv_obj_align(left, LV_ALIGN_LEFT_MID, 8, 0);
  on_click(left, [] { turn_shelf(-1); });
  lv_obj_t* right = button(layer, LV_SYMBOL_RIGHT, colors::pink, 44, 60);
  lv_obj_align(right, LV_ALIGN_RIGHT_MID, -8, 0);
  on_click(right, [] { turn_shelf(1); });
  lv_obj_t* back = button(layer, "Back", colors::accent, 120, 36);
  lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -26);
  on_click(back, [] { open_overlay(progress_overlay); }); // back to where it was opened from
}

static void refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  set_text(s_shelf, "%s", pet::trophy_shelf_name(s_shelf_shown));
  set_text(s_count, "%d of %d trophies won  -  shelf %d of %d", g.trophies_won(), pet::kTrophyCount, s_shelf_shown + 1,
           pet::kTrophyShelves);
  int row = 0;
  for (int trophy = 0; trophy < pet::kTrophyCount && row < kRows; trophy++) {
    pet::TrophyInfo info = pet::trophy_info(trophy);
    if (info.shelf != s_shelf_shown) continue;
    s_row_trophy[row] = trophy;
    if (g.trophy_won(trophy)) {
      set_text(s_rows[row], "%s %s", LV_SYMBOL_OK, info.name);
      set_text_color(s_rows[row], tier_color(info.tier));
    } else {
      set_text(s_rows[row], "%s  %d/%d", info.name, g.trophy_progress(trophy, t), info.need);
      set_text_color(s_rows[row], colors::dim);
    }
    show(s_rows[row], true);
    row++;
  }
  for (; row < kRows; row++) {
    s_row_trophy[row] = -1;
    show(s_rows[row], false);
  }
}

const Overlay trophies_overlay = {
    .name = "Trophies",
    .create = create,
    .refresh = refresh,
    .on_open = [] { sound("tap"); },
};

} // namespace ui
