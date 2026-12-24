// Season (opened from Progress): the season of the year and its track. The tier reached, a bar of the XP towards the
// next one, what the next few tiers pay, the season's three items (at tiers 10, 20 and 30, ticked once reached), its
// rug in the shop until the season ends, and the boss of its last week. "Back" goes back to Progress.
#include "ui/page.hpp"

namespace ui {

static const int kNextRows = 3; // the tiers after the one reached

// ============================================================ Widgets
static lv_obj_t* s_name; // "Snowfall season"
static lv_obj_t* s_when; // "January and February - 23 days left"
static lv_obj_t* s_tier; // "Tier 7 of 30"
static lv_obj_t* s_bar;  // XP towards the next tier
static lv_obj_t* s_xp;   // "420 / 700 XP to tier 8"
static lv_obj_t* s_next[kNextRows];
static lv_obj_t* s_items[3]; // the track's items
static lv_obj_t* s_extras;   // the rug and the boss

static void create(lv_obj_t* layer) {
  s_name = label(layer, &lv_font_montserrat_28, colors::pink);
  lv_obj_align(s_name, LV_ALIGN_TOP_MID, 0, 34);
  s_when = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_when, LV_ALIGN_TOP_MID, 0, 72);
  s_tier = label(layer, &lv_font_montserrat_20, colors::gold);
  lv_obj_align(s_tier, LV_ALIGN_TOP_MID, 0, 100);
  s_bar = bar(layer, 260, 12, colors::gold);
  lv_obj_align(s_bar, LV_ALIGN_TOP_MID, 0, 132);
  s_xp = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_xp, LV_ALIGN_TOP_MID, 0, 150);
  for (int i = 0; i < kNextRows; i++) {
    s_next[i] = label(layer, &lv_font_montserrat_16, colors::text);
    lv_obj_align(s_next[i], LV_ALIGN_TOP_MID, 0, 180 + i * 24);
  }
  for (int i = 0; i < 3; i++) {
    s_items[i] = label(layer, &lv_font_montserrat_16, colors::dim);
    lv_obj_align(s_items[i], LV_ALIGN_TOP_MID, 0, 262 + i * 24);
  }
  s_extras = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_set_style_text_align(s_extras, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s_extras, LV_ALIGN_TOP_MID, 0, 342);
  lv_obj_t* back = button(layer, "Back", colors::accent, 120, 36);
  lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -26);
  on_click(back, [] { open_overlay(progress_overlay); }); // back to where it was opened from
}

static void refresh() {
  pet::Game& g = game();
  int today = pet::day_of(now());
  int season = pet::season_of_day(today);
  int days_left = 0; // after today
  while (days_left < 62 && pet::season_id(today + days_left + 1) == pet::season_id(today)) days_left++;
  set_text(s_name, "%s season", pet::season_name(season));
  set_text(s_when, "%s  -  %d day%s left", pet::season_months(season), days_left + 1, days_left == 0 ? "" : "s");

  int tier = g.season_tier();
  set_text(s_tier, "Tier %d of %d", tier, pet::balance::kSeasonTiers);
  bool full = tier >= pet::balance::kSeasonTiers;
  lv_bar_set_value(s_bar, full ? 100 : 100 * g.season_xp_in_tier() / pet::balance::kSeasonTierXp, LV_ANIM_OFF);
  if (full)
    set_text(s_xp, "The track is full - well done!");
  else
    set_text(s_xp, "%d / %d XP to tier %d", g.season_xp_in_tier(), pet::balance::kSeasonTierXp, tier + 1);
  for (int i = 0; i < kNextRows; i++) {
    int next = tier + 1 + i;
    show(s_next[i], next <= pet::balance::kSeasonTiers);
    if (next <= pet::balance::kSeasonTiers)
      set_text(s_next[i], "Tier %d: %s", next, pet::season_tier_reward(season, next).c_str());
  }

  for (int i = 0; i < 3; i++) {
    int at = (i + 1) * pet::balance::kSeasonItemEvery;
    const char* name = pet::kCatalog[pet::season_item(season, i)].name;
    if (tier >= at) {
      set_text(s_items[i], "%s %s", LV_SYMBOL_OK, name);
      set_text_color(s_items[i], colors::gold);
    } else {
      set_text(s_items[i], "Tier %d: %s", at, name);
      set_text_color(s_items[i], colors::dim);
    }
  }
  const char* boss = nullptr;
  for (int week = pet::week_of_day(today); !boss && week <= pet::week_of_day(today + days_left); week++)
    boss = pet::season_boss_name(week);
  set_text(s_extras, "In the shop this season: %s\nThe last week's boss: %s",
           pet::kCatalog[pet::season_item(season, 3)].name, boss ? boss : "the usual");
}

const Overlay season_overlay = {
    .name = "Season",
    .create = create,
    .refresh = refresh,
    .on_open = [] { sound("tap"); },
};

} // namespace ui
