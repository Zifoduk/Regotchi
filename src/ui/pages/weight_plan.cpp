// Weight plan (below Weigh-in): your pace, whether you're ahead or behind, a chart of
// the plan line against your 7-day average, and this week's target.
#include <algorithm>
#include <cmath>

#include "ui/page.hpp"

namespace ui {

static const int kChartDays = 42;  // six weeks on screen

// ============================================================ Widgets
static lv_obj_t* s_empty;  // shown before the first weigh-in
static lv_obj_t* s_body;   // everything else, shown once there is a plan
static lv_obj_t* s_pace;
static lv_obj_t* s_status;
static lv_obj_t* s_chart;
static lv_chart_series_t* s_plan_line;
static lv_chart_series_t* s_average_line;
static lv_obj_t* s_week;
static lv_obj_t* s_weeks_met;

static void create(lv_obj_t* tile) {
  page_title(tile, "Weight plan");
  s_empty = label(tile, &lv_font_montserrat_16, colors::dim,
                  "Your plan starts with\nyour first weigh-in.\n\n" LV_SYMBOL_DOWN "  Swipe down to weigh in");
  lv_obj_center(s_empty);

  s_body = container(tile);
  s_pace = label(s_body, &lv_font_montserrat_16, colors::text);
  lv_obj_align(s_pace, LV_ALIGN_TOP_MID, 0, 76);
  s_status = label(s_body, &lv_font_montserrat_20, colors::vitamins);
  lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 100);

  s_chart = lv_chart_create(s_body);
  lv_obj_set_size(s_chart, 330, 130);
  lv_obj_align(s_chart, LV_ALIGN_TOP_MID, 0, 134);
  lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(s_chart, kChartDays);
  lv_chart_set_div_line_count(s_chart, 3, 0);
  lv_obj_set_style_bg_color(s_chart, colors::panel, 0);
  lv_obj_set_style_border_width(s_chart, 0, 0);
  lv_obj_set_style_radius(s_chart, 12, 0);
  lv_obj_set_style_pad_all(s_chart, 10, 0);
  lv_obj_set_style_line_color(s_chart, lv_color_hex(0x33303A), LV_PART_MAIN);
  lv_obj_set_style_line_width(s_chart, 3, LV_PART_ITEMS);
  lv_obj_set_style_width(s_chart, 0, LV_PART_INDICATOR);  // no dots on the points
  lv_obj_set_style_height(s_chart, 0, LV_PART_INDICATOR);
  lv_obj_remove_flag(s_chart, LV_OBJ_FLAG_CLICKABLE);
  s_plan_line = lv_chart_add_series(s_chart, colors::dim, LV_CHART_AXIS_PRIMARY_Y);
  s_average_line = lv_chart_add_series(s_chart, colors::accent, LV_CHART_AXIS_PRIMARY_Y);

  lv_obj_t* legend = label(s_body, &lv_font_montserrat_14, colors::dim, "");
  lv_label_set_recolor(legend, true);  // #RRGGBB text# colours part of the text
  lv_label_set_text(legend, "#8C8494 - plan#    #F38AAD - your 7-day average#");
  lv_obj_align(legend, LV_ALIGN_TOP_MID, 0, 268);

  s_week = label(s_body, &lv_font_montserrat_16, colors::text);
  lv_obj_align(s_week, LV_ALIGN_TOP_MID, 0, 292);
  s_weeks_met = label(s_body, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(s_weeks_met, LV_ALIGN_TOP_MID, 0, 316);
  lv_obj_t* change = button(s_body, "Change plan", colors::accent, 170, 42);
  lv_obj_align(change, LV_ALIGN_TOP_MID, 0, 348);
  on_click(change, [] {
    go_to(settings_page);
    settings_scroll_to_plan();
  });
}

// The chart: the plan line and the 7-day average, from the plan's start
// (or, once the plan is older, the last five weeks and the coming week).
static void refresh_chart() {
  pet::Game& g = game();
  int today = pet::day_of(now());
  int first_day = std::max(g.state.plan.start_day, today + 7 - (kChartDays - 1));

  float plan_kg[kChartDays], average_kg[kChartDays];
  bool has_average[kChartDays];
  float lowest = 1e9f, highest = -1e9f;
  for (int i = 0; i < kChartDays; i++) {
    int d = first_day + i;
    plan_kg[i] = g.plan_kg_at(d);
    has_average[i] = false;
    if (d <= today) {  // no average for days still to come
      pet::WeekAverage average = g.weekly_average(d);
      has_average[i] = average.has_data;
      average_kg[i] = average.kg;
    }
    lowest = std::min(lowest, plan_kg[i]);
    highest = std::max(highest, plan_kg[i]);
    if (has_average[i]) {
      lowest = std::min(lowest, average_kg[i]);
      highest = std::max(highest, average_kg[i]);
    }
  }

  // The chart works in whole numbers, so it plots tenths of a kilogram.
  int y_min = (int)std::floor(lowest * 10.f) - 5, y_max = (int)std::ceil(highest * 10.f) + 5;
  lv_chart_set_axis_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, y_min, y_max);
  int32_t* plan_points = lv_chart_get_series_y_array(s_chart, s_plan_line);
  int32_t* average_points = lv_chart_get_series_y_array(s_chart, s_average_line);
  for (int i = 0; i < kChartDays; i++) {
    plan_points[i] = (int32_t)std::lround(plan_kg[i] * 10.f);
    average_points[i] = has_average[i] ? (int32_t)std::lround(average_kg[i] * 10.f) : LV_CHART_POINT_NONE;
  }
  lv_chart_refresh(s_chart);
}

static void refresh() {
  pet::Game& g = game();
  pet::PlanInfo plan = g.plan(now());
  show(s_empty, !plan.active);
  show(s_body, plan.active);
  if (!plan.active) return;

  std::string by = plan.goal_day >= 0 ? date_text(plan.goal_day) : "-";
  set_text(s_pace, "%.1f kg/week  -  goal %.1f kg by %s%s", plan.pace, g.state.goal_kg, by.c_str(),
           plan.capped ? "\n(date moved: pace capped for safety)" : "");
  if (plan.status > 0) {
    set_text_color(s_status, colors::vitamins);
    set_text(s_status, "Ahead by %.1f kg", -plan.diff);
  } else if (plan.status < 0) {
    set_text_color(s_status, colors::alert);
    set_text(s_status, "Behind by %.1f kg", plan.diff);
  } else {
    set_text_color(s_status, colors::vitamins);
    set_text(s_status, "On track");
  }

  refresh_chart();

  set_text(s_week, "This week: reach %.1f kg by %s", plan.week_target, date_text(plan.week_end_day).c_str());
  if (plan.weeks_total == 0) set_text(s_weeks_met, "First plan week in progress");
  else set_text(s_weeks_met, "Weeks on target: %d of %d", plan.weeks_met, plan.weeks_total);
}

const Page weight_plan_page = {
    .name = "Weight plan",
    .create = create,
    .refresh = refresh,
    .background = "view_1",
};

}  // namespace ui
