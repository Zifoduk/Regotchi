// Weight plan (below Weigh-in): your pace, whether you're ahead or behind, a chart of
// the plan line against your 7-day average with a 3-week forecast (where your trend is
// heading and the pace you need), and this week's target.
#include <algorithm>
#include <cmath>

#include "ui/page.hpp"

namespace ui {

static const int kChartDays = 42;     // six weeks on screen
static const int kForecastDays = 21;  // three of them still to come
static const int kChartWidth = 290, kChartHeight = 112, kChartPad = 10;
static const int kAxisLabels = 3;  // kg labels at the top, middle and bottom division lines

// ============================================================ Widgets
static lv_obj_t* s_empty;  // shown before the first weigh-in
static lv_obj_t* s_body;   // everything else, shown once there is a plan
static lv_obj_t* s_pace;
static lv_obj_t* s_status;
static lv_obj_t* s_chart;
static lv_chart_series_t* s_plan_line;
static lv_chart_series_t* s_average_line;
static lv_chart_series_t* s_trend_line;
static lv_chart_series_t* s_required_line;
static lv_chart_cursor_t* s_today_marker;
static lv_obj_t* s_kg_labels[kAxisLabels];  // top to bottom
static lv_obj_t* s_first_date;
static lv_obj_t* s_today_label;
static lv_obj_t* s_last_date;
static lv_obj_t* s_forecast;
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

  // A dark panel behind the chart, its scales and the legend, so they read over the background picture.
  lv_obj_t* panel = container(s_body);
  lv_obj_set_size(panel, 370, 156);
  lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 128);
  lv_obj_set_style_bg_color(panel, colors::panel, 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(panel, 12, 0);

  s_chart = lv_chart_create(s_body);
  lv_obj_set_size(s_chart, kChartWidth, kChartHeight);
  lv_obj_align(s_chart, LV_ALIGN_TOP_MID, 28, 128);  // off centre, to leave room for the kg labels
  lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(s_chart, kChartDays);
  lv_chart_set_div_line_count(s_chart, kAxisLabels, 0);
  lv_obj_set_style_bg_opa(s_chart, LV_OPA_TRANSP, 0);  // the panel shows through
  lv_obj_set_style_border_width(s_chart, 0, 0);
  lv_obj_set_style_pad_all(s_chart, kChartPad, 0);
  lv_obj_set_style_line_color(s_chart, lv_color_hex(0x33303A), LV_PART_MAIN);
  lv_obj_set_style_line_width(s_chart, 3, LV_PART_ITEMS);
  lv_obj_set_style_width(s_chart, 0, LV_PART_INDICATOR);  // no dots on the points
  lv_obj_set_style_height(s_chart, 0, LV_PART_INDICATOR);
  lv_obj_set_style_line_width(s_chart, 1, LV_PART_CURSOR);
  lv_obj_set_style_width(s_chart, 0, LV_PART_CURSOR);  // just the line, no dot
  lv_obj_remove_flag(s_chart, LV_OBJ_FLAG_CLICKABLE);
  // LVGL draws the first series on top: your average, then the forecasts, then the plan underneath.
  s_average_line = lv_chart_add_series(s_chart, colors::accent, LV_CHART_AXIS_PRIMARY_Y);
  s_trend_line = lv_chart_add_series(s_chart, colors::gold, LV_CHART_AXIS_PRIMARY_Y);
  s_required_line = lv_chart_add_series(s_chart, colors::vitamins, LV_CHART_AXIS_PRIMARY_Y);
  s_plan_line = lv_chart_add_series(s_chart, colors::dim, LV_CHART_AXIS_PRIMARY_Y);
  s_today_marker = lv_chart_add_cursor(s_chart, colors::dim, LV_DIR_VER);

  // The kg scale, beside the division lines (top, middle, bottom of the plotting area).
  int plot_height = kChartHeight - 2 * kChartPad;
  for (int i = 0; i < kAxisLabels; i++) {
    s_kg_labels[i] = label(s_body, &lv_font_montserrat_14, colors::dim);
    lv_obj_set_width(s_kg_labels[i], 56);
    lv_obj_set_style_text_align(s_kg_labels[i], LV_TEXT_ALIGN_RIGHT, 0);
    int y = -plot_height / 2 + i * plot_height / (kAxisLabels - 1);
    lv_obj_align_to(s_kg_labels[i], s_chart, LV_ALIGN_OUT_LEFT_MID, -6, y);
  }

  // The dates along the bottom. "Today" moves with the marker, in refresh().
  s_first_date = label(s_body, &lv_font_montserrat_14, colors::dim);
  lv_obj_align_to(s_first_date, s_chart, LV_ALIGN_OUT_BOTTOM_LEFT, kChartPad - 4, 2);
  s_last_date = label(s_body, &lv_font_montserrat_14, colors::dim);
  lv_obj_set_width(s_last_date, 60);
  lv_obj_set_style_text_align(s_last_date, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_align_to(s_last_date, s_chart, LV_ALIGN_OUT_BOTTOM_RIGHT, -kChartPad + 4, 2);
  s_today_label = label(s_body, &lv_font_montserrat_14, colors::text, "Today");
  lv_obj_set_width(s_today_label, 60);
  lv_obj_set_style_text_align(s_today_label, LV_TEXT_ALIGN_CENTER, 0);

  lv_obj_t* legend = label(s_body, &lv_font_montserrat_14, colors::dim, "");
  lv_label_set_recolor(legend, true);  // #RRGGBB text# colours part of the text
  lv_label_set_text(legend, "#8C8494 plan#   #F38AAD average#   #FFD966 trend#   #7BD88F needed#");
  lv_obj_align(legend, LV_ALIGN_TOP_MID, 0, 262);

  s_forecast = label(s_body, &lv_font_montserrat_14, colors::text);
  lv_obj_set_style_text_align(s_forecast, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s_forecast, LV_ALIGN_TOP_MID, 0, 290);

  s_week = label(s_body, &lv_font_montserrat_16, colors::text);
  lv_obj_align(s_week, LV_ALIGN_TOP_MID, 0, 312);
  s_weeks_met = label(s_body, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(s_weeks_met, LV_ALIGN_TOP_MID, 0, 334);
  lv_obj_t* change = button(s_body, "Change plan", colors::accent, 170, 40);
  lv_obj_align(change, LV_ALIGN_TOP_MID, 0, 362);
  on_click(change, [] {
    go_to(settings_page);
    settings_scroll_to_plan();
  });
}

// A straight line that is at `kg_today` today and changes by `kg_per_week` lost each week.
static float line_kg(float kg_today, float kg_per_week, int days_from_today) {
  return kg_today - kg_per_week * (float)days_from_today / 7.f;
}

// The chart: the plan line and the 7-day average up to today, then the trend and the pace
// needed for the next three weeks. Shows the plan's start, or once the plan is older,
// the last three weeks and the coming three.
static void refresh_chart(const pet::PlanInfo& plan) {
  pet::Game& g = game();
  int today = pet::day_of(now());
  int first_day = std::max(g.state.plan.start_day, today + kForecastDays - (kChartDays - 1));
  int last_day = first_day + kChartDays - 1;

  float plan_kg[kChartDays], average_kg[kChartDays], trend_kg[kChartDays], required_kg[kChartDays];
  bool has_average[kChartDays], in_forecast[kChartDays];
  float lowest = 1e9f, highest = -1e9f;
  auto include = [&](float kg) {
    lowest = std::min(lowest, kg);
    highest = std::max(highest, kg);
  };
  for (int i = 0; i < kChartDays; i++) {
    int d = first_day + i;
    plan_kg[i] = g.plan_kg_at(d);
    include(plan_kg[i]);
    has_average[i] = false;
    if (d <= today) {  // no average for days still to come
      pet::WeekAverage average = g.weekly_average(d);
      has_average[i] = average.has_data;
      average_kg[i] = average.kg;
      if (has_average[i]) include(average_kg[i]);
    }
    in_forecast[i] = d >= today && d <= today + kForecastDays;
    trend_kg[i] = line_kg(plan.trend_kg, plan.trend_pace, d - today);
    // The needed line stops at the goal, like the plan line. (Not std::clamp: see plan_kg_at.)
    required_kg[i] = std::max(g.state.goal_kg, line_kg(plan.required_kg, plan.required_pace, d - today));
    if (in_forecast[i] && plan.has_trend) include(trend_kg[i]);
    if (in_forecast[i] && plan.has_required) include(required_kg[i]);
  }

  // Whole kilograms at the top and bottom, and an even span so the middle line is whole too.
  int bottom_kg = (int)std::floor(lowest - 0.3f), top_kg = (int)std::ceil(highest + 0.3f);
  if ((top_kg - bottom_kg) % 2 != 0) top_kg++;
  for (int i = 0; i < kAxisLabels; i++) {
    set_text(s_kg_labels[i], "%d kg", top_kg - i * (top_kg - bottom_kg) / (kAxisLabels - 1));
  }

  // The chart works in whole numbers, so it plots tenths of a kilogram.
  lv_chart_set_axis_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, bottom_kg * 10, top_kg * 10);
  auto tenths = [](float kg) { return (int32_t)std::lround(kg * 10.f); };
  int32_t* plan_points = lv_chart_get_series_y_array(s_chart, s_plan_line);
  int32_t* average_points = lv_chart_get_series_y_array(s_chart, s_average_line);
  int32_t* trend_points = lv_chart_get_series_y_array(s_chart, s_trend_line);
  int32_t* required_points = lv_chart_get_series_y_array(s_chart, s_required_line);
  for (int i = 0; i < kChartDays; i++) {
    plan_points[i] = tenths(plan_kg[i]);
    average_points[i] = has_average[i] ? tenths(average_kg[i]) : LV_CHART_POINT_NONE;
    trend_points[i] = in_forecast[i] && plan.has_trend ? tenths(trend_kg[i]) : LV_CHART_POINT_NONE;
    required_points[i] = in_forecast[i] && plan.has_required ? tenths(required_kg[i]) : LV_CHART_POINT_NONE;
  }
  lv_chart_refresh(s_chart);

  // The x axis: first and last date, and "Today" under the marker line.
  int today_index = today - first_day;
  lv_chart_set_cursor_point(s_chart, s_today_marker, s_plan_line, (uint32_t)today_index);
  int plot_width = kChartWidth - 2 * kChartPad;
  int today_x = kChartPad + today_index * plot_width / (kChartDays - 1);
  lv_obj_align_to(s_today_label, s_chart, LV_ALIGN_OUT_BOTTOM_LEFT, today_x - 30, 2);
  set_text(s_first_date, "%s", date_text(first_day).c_str());
  set_text(s_last_date, "%s", date_text(last_day).c_str());
  show(s_first_date, today_x > 70);  // room for both labels
}

// One line under the chart: where the trend is heading and the pace needed.
static void refresh_forecast(const pet::PlanInfo& plan) {
  std::string trend = plan.has_trend ? format("Trend %+.1f kg/wk", -plan.trend_pace) : "No trend yet";
  std::string needed = plan.has_required   ? format("needed %+.1f kg/wk", -plan.required_pace)
                       : plan.goal_reached ? "goal reached"
                                           : "goal date passed";
  set_text(s_forecast, "%s  -  %s", trend.c_str(), needed.c_str());
  bool on_pace = plan.has_trend && (!plan.has_required || plan.trend_pace >= plan.required_pace);
  set_text_color(s_forecast, !plan.has_trend ? colors::text : on_pace ? colors::vitamins : colors::gold);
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

  refresh_chart(plan);
  refresh_forecast(plan);

  set_text(s_week, "This week: reach %.1f kg by %s", plan.week_target, date_text(plan.week_end_day).c_str());
  if (plan.weeks_total == 0)
    set_text(s_weeks_met, "First plan week in progress");
  else
    set_text(s_weeks_met, "Weeks on target: %d of %d", plan.weeks_met, plan.weeks_total);
}

const Page weight_plan_page = {
    .name = "Weight plan",
    .create = create,
    .refresh = refresh,
    .background = "view_1",
};

}  // namespace ui
