// Weigh-in: set your weight with - and + and log it. Shows when the next weigh-in
// is due and a summary of your progress. Swipe up for the Weight plan page.
#include <cmath>

#include "ui/page.hpp"

namespace ui {

// ============================================================ Widgets
static lv_obj_t* s_value;  // "70.2"
static lv_obj_t* s_banner; // "Weigh-in due!" / "Logged today"
static lv_obj_t* s_info;   // 7-day average, kg lost, goal, body stage

// ============================================================ Page state
static float s_kg = 0;         // the weight on screen
static bool s_changed = false; // the user has pressed - or + since the last weigh-in

static void step(int tenths) {
  if (s_kg <= 0) s_kg = 70.f;
  s_kg = std::round((s_kg + tenths * 0.1f) * 10.f) / 10.f; // keep it to one decimal place
  s_changed = true;
}

static void create(lv_obj_t* tile) {
  page_title(tile, "Weigh-in");
  s_value = label(tile, &lv_font_montserrat_48, colors::text);
  lv_obj_align(s_value, LV_ALIGN_CENTER, 0, -95);
  lv_obj_t* unit = label(tile, &lv_font_montserrat_16, colors::dim, "kg");
  lv_obj_align(unit, LV_ALIGN_CENTER, 0, -55);

  lv_obj_t* minus = button(tile, LV_SYMBOL_MINUS, colors::accent, 64, 64);
  lv_obj_align(minus, LV_ALIGN_CENTER, -135, -90);
  on_click_and_repeat(minus, [] { step(-1); });
  lv_obj_t* plus = button(tile, LV_SYMBOL_PLUS, colors::accent, 64, 64);
  lv_obj_align(plus, LV_ALIGN_CENTER, 135, -90);
  on_click_and_repeat(plus, [] { step(+1); });

  lv_obj_t* save = button(tile, "Log weight", colors::accent, 180, 52);
  button_fill(save, colors::accent, colors::ink);
  lv_obj_align(save, LV_ALIGN_CENTER, 0, -2);
  on_click(save, [] {
    if (s_kg <= 0) return;
    game().log_weight(s_kg, now());
    s_changed = false;
    toast("Weight logged");
    go_home();
  });

  s_banner = label(tile, &lv_font_montserrat_16, colors::alert);
  lv_obj_align(s_banner, LV_ALIGN_CENTER, 0, 50);
  s_info = label(tile, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_info, LV_ALIGN_CENTER, 0, 100);
  lv_obj_t* hint = label(tile, &lv_font_montserrat_14, colors::pink, LV_SYMBOL_UP "  Swipe up for your plan");
  lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -50);
}

static void refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  pet::WeightInfo w = g.weight(t);
  if (!s_changed) s_kg = w.has_data ? w.latest : 70.f; // start from the last weigh-in
  set_text(s_value, "%.1f", s_kg);

  if (!w.has_data) {
    set_text(s_banner, "First weigh-in needed");
    set_text(s_info, "Your cat's body follows your\n7-day average weight.");
    return;
  }
  if (w.weigh_in_due) {
    set_text_color(s_banner, colors::alert);
    set_text(s_banner, "Weigh-in due! (%d days)", w.days_since);
  } else {
    set_text_color(s_banner, colors::vitamins);
    if (g.day(pet::day_of(t)).weighed)
      set_text(s_banner, LV_SYMBOL_OK " Logged today");
    else
      set_text(s_banner, "Next weigh-in in %d days", pet::balance::kWeighInIntervalDays - w.days_since);
  }
  set_text(s_info, "7-day avg %.1f kg  -  lost %.1f kg\nGoal %.1f kg  -  body stage %d / %d", w.avg7, w.lost, w.goal,
           w.shown_stage + 1, pet::balance::kBodyStages);
}

const Page weigh_in_page = {
    .name = "Weigh-in",
    .create = create,
    .refresh = refresh,
    .background = "view_weight",
};

} // namespace ui
