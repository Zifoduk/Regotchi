// Report card: on Sunday evening it takes the wrap-up's place. The cat presents the week: a grade from the
// share of daily goals met, perfect days, coins, how the weekly boss fared, and the streak.
// Tap "See you next week" to dismiss it; until then it comes back each time the screen wakes. After midnight the
// title says it is last week's report. ui.cpp opens it (see present_ceremony).
#include "ui/page.hpp"

namespace ui {

static const int kGradeSize = 96;

// ============================================================ Widgets
static lv_obj_t* s_title; // "Week report", or "Last week's report" after midnight
static lv_obj_t* s_grade_disc;
static lv_obj_t* s_grade;
static lv_obj_t* s_comment; // a kind word for the grade
static lv_obj_t* s_goals;
static lv_obj_t* s_extras; // perfect days and coins
static lv_obj_t* s_boss_picture;
static lv_obj_t* s_boss;
static lv_obj_t* s_flame;
static lv_obj_t* s_streak;

// ============================================================ Page state
static bool s_boss_lying = false; // the boss picture is turned on its side

static void create(lv_obj_t* layer) {
  s_title = label(layer, &lv_font_montserrat_28, colors::pink);
  lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 34);

  s_grade_disc = lv_obj_create(layer);
  lv_obj_remove_style_all(s_grade_disc);
  lv_obj_set_size(s_grade_disc, kGradeSize, kGradeSize);
  lv_obj_set_style_radius(s_grade_disc, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(s_grade_disc, colors::panel, 0);
  lv_obj_set_style_bg_opa(s_grade_disc, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(s_grade_disc, 4, 0);
  lv_obj_remove_flag(s_grade_disc, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(s_grade_disc, LV_ALIGN_TOP_MID, 0, 74);
  s_grade = label(s_grade_disc, &lv_font_montserrat_48, colors::gold);
  lv_obj_center(s_grade);

  s_comment = label(layer, &lv_font_montserrat_16, colors::pink);
  lv_obj_align(s_comment, LV_ALIGN_TOP_MID, 0, 178);
  s_goals = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_align(s_goals, LV_ALIGN_TOP_MID, 0, 204);
  s_extras = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_extras, LV_ALIGN_TOP_MID, 0, 228);

  lv_obj_t* disc = backdrop(layer, 72);
  lv_obj_align(disc, LV_ALIGN_TOP_MID, -100, 252);
  s_boss_picture = sprite(layer, "boss_blob", 2);
  lv_obj_align_to(s_boss_picture, disc, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_transform_pivot_x(s_boss_picture, lv_pct(50), 0);
  lv_obj_set_style_transform_pivot_y(s_boss_picture, lv_pct(50), 0);
  s_boss = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_set_style_text_align(s_boss, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(s_boss, LV_ALIGN_TOP_LEFT, 196, 264);

  s_flame = sprite(layer, "icon_flame_1", 1);
  lv_obj_align(s_flame, LV_ALIGN_TOP_MID, -60, 334);
  s_streak = label(layer, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(s_streak, LV_ALIGN_TOP_MID, 14, 340);

  lv_obj_t* done = button(layer, "See you next week", colors::accent, 200, 44);
  lv_obj_align(done, LV_ALIGN_BOTTOM_MID, 0, -34);
  on_click(done, dismiss_evening_recap);
}

static void refresh() {
  pet::Game& g = game();
  pet::WeekReport report = g.week_report(pet::day_of(now()));
  set_text(s_title, "%s", pet::day_minute(now()) >= 24 * 60 ? "Last week's report" : "Week report");

  lv_color_t grade_color = colors::activity;
  const char* comment = "A fresh week starts tomorrow";
  if (report.grade == 'A') {
    grade_color = colors::gold;
    comment = "A purr-fect week!";
  } else if (report.grade == 'B') {
    grade_color = colors::vitamins;
    comment = "A great week";
  } else if (report.grade == 'C') {
    grade_color = colors::water;
    comment = "A good week";
  }
  set_text(s_grade, "%c", report.grade);
  set_text_color(s_grade, grade_color);
  set_border_color(s_grade_disc, grade_color);
  set_text(s_comment, "%s", comment);
  set_text(s_goals, "%d of %d daily goals met", report.goals_met, report.goals_possible);
  set_text(s_extras, "%d perfect day%s  -  +%d coins", report.perfect_days, report.perfect_days == 1 ? "" : "s",
           report.coins);

  set_sprite(s_boss_picture, boss_sprite(pet::week_of_day(pet::day_of(now())), 1, 1));
  if (report.boss_defeated)
    set_text(s_boss, "You beat the\n%s!", report.boss);
  else
    set_text(s_boss, "The %s\ngot away (%d HP left)", report.boss, report.boss_hp);
  if (report.boss_defeated != s_boss_lying) { // a beaten boss lies on its side
    s_boss_lying = report.boss_defeated;
    lv_obj_set_style_transform_rotation(s_boss_picture, s_boss_lying ? 900 : 0, 0);
  }

  int streak = g.state.streaks.overall;
  std::string flame = flame_sprite(streak);
  show(s_flame, !flame.empty());
  if (!flame.empty()) set_sprite(s_flame, flame);
  if (streak > 0)
    set_text(s_streak, "%d-day streak", streak);
  else
    set_text(s_streak, "No streak yet");
}

const Overlay report_card_overlay = {
    .name = "Report card",
    .create = create,
    .refresh = refresh,
    .on_open = [] { sound("fanfare"); },
};

} // namespace ui
