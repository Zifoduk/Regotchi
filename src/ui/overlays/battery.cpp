// Battery (opened from Settings): the charge now, a chart of the charge over the last 24 hours (pink on battery,
// green while charging, gaps while the device was off), and how long the battery is expected to last, worked out
// from how fast it has been draining in the device's battery log. Tap the X to close.
#include <algorithm>
#include <vector>

#include "ui/page.hpp"

namespace ui {

constexpr int kChartHours = 24;
constexpr int kChartStepMinutes = 15;                                  // one chart point per 15 minutes
constexpr int kChartPoints = kChartHours * 60 / kChartStepMinutes + 1; // both ends included
constexpr int kChartWidth = 290, kChartHeight = 132, kChartPad = 10;
constexpr pet::Time kMaxGap = 15 * pet::kMinute; // samples further apart than this: the device was off in between
constexpr float kMinHoursMeasured = 1.0f;        // less time on battery than this in the log: too soon to tell
constexpr uint32_t kReloadMs = 60 * 1000;        // re-read the log once a minute while open (it reads flash)

// ============================================================ Widgets
static lv_obj_t* s_percent;
static lv_obj_t* s_state; // "On battery" / "Charging" / "Full"
static lv_obj_t* s_chart;
static lv_chart_series_t* s_battery_line;
static lv_chart_series_t* s_charging_line;
static lv_obj_t* s_estimate; // "About 6 h 20 min left"
static lv_obj_t* s_detail;   // the drain rate, or why there is no estimate yet

// ============================================================ Overlay state
static std::vector<hal::BatterySample> s_history;
static uint32_t s_loaded_at = 0; // lv_tick_get() when s_history was read

// How fast the battery drains, measured over all the time on battery in the log. That mixes screen-on, dimmed and
// off time as the device was really used, so it predicts the next hours well if the use stays the same.
struct Drain {
  float percent_per_hour = 0;
  float hours_measured = 0; // time on battery the rate is based on
};

static Drain measure_drain(const std::vector<hal::BatterySample>& samples) {
  int dropped = 0;
  pet::Time seconds = 0;
  for (size_t i = 1; i < samples.size(); i++) {
    const hal::BatterySample& a = samples[i - 1];
    const hal::BatterySample& b = samples[i];
    if (!a.present || !b.present || a.plugged_in || b.plugged_in || b.start) continue;
    pet::Time gap = b.time - a.time;
    if (gap <= 0 || gap > kMaxGap) continue;
    dropped += a.percent - b.percent;
    seconds += gap;
  }
  Drain drain;
  drain.hours_measured = (float)seconds / pet::kHour;
  if (seconds > 0) drain.percent_per_hour = (float)dropped / drain.hours_measured;
  return drain;
}

// 380 -> "6 h 20 min", 45 -> "45 min".
static std::string duration_text(int minutes) {
  if (minutes < 60) return format("%d min", minutes);
  if (minutes % 60 == 0 || minutes >= 10 * 60) return format("%d h", (minutes + 30) / 60);
  return format("%d h %d min", minutes / 60, minutes % 60);
}

static void create(lv_obj_t* layer) {
  page_title(layer, "Battery");
  s_percent = label(layer, &lv_font_montserrat_28, colors::text);
  lv_obj_align(s_percent, LV_ALIGN_TOP_MID, 0, 72);
  s_state = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_state, LV_ALIGN_TOP_MID, 0, 106);

  // A dark panel behind the chart and its scales.
  lv_obj_t* panel = container(layer);
  lv_obj_set_size(panel, 370, kChartHeight + 26);
  lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, 130);
  lv_obj_set_style_bg_color(panel, colors::panel, 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(panel, 12, 0);

  s_chart = lv_chart_create(layer);
  lv_obj_set_size(s_chart, kChartWidth, kChartHeight);
  lv_obj_align(s_chart, LV_ALIGN_TOP_MID, 26, 130); // off centre, to leave room for the % scale
  lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(s_chart, kChartPoints);
  lv_chart_set_axis_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
  lv_chart_set_div_line_count(s_chart, 3, 0);
  lv_obj_set_style_bg_opa(s_chart, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(s_chart, 0, 0);
  lv_obj_set_style_pad_all(s_chart, kChartPad, 0);
  lv_obj_set_style_line_color(s_chart, lv_color_hex(0x33303A), LV_PART_MAIN);
  lv_obj_set_style_line_width(s_chart, 3, LV_PART_ITEMS);
  lv_obj_set_style_width(s_chart, 0, LV_PART_INDICATOR); // no dots on the points
  lv_obj_set_style_height(s_chart, 0, LV_PART_INDICATOR);
  lv_obj_remove_flag(s_chart, LV_OBJ_FLAG_CLICKABLE);
  s_charging_line = lv_chart_add_series(s_chart, colors::vitamins, LV_CHART_AXIS_PRIMARY_Y);
  s_battery_line = lv_chart_add_series(s_chart, colors::accent, LV_CHART_AXIS_PRIMARY_Y);

  // The % scale beside the division lines, and the hours under the chart.
  static const char* const kPercentLabels[] = {"100%", "50%", "0%"};
  int plot_height = kChartHeight - 2 * kChartPad;
  for (int i = 0; i < 3; i++) {
    lv_obj_t* scale = label(layer, &lv_font_montserrat_14, colors::dim, kPercentLabels[i]);
    lv_obj_set_style_text_align(scale, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align_to(scale, s_chart, LV_ALIGN_OUT_LEFT_TOP, -2, kChartPad + i * plot_height / 2 - 8);
  }
  static const char* const kHourLabels[] = {"24 h ago", "12 h", "Now"};
  static const lv_align_t kHourAligns[] = {LV_ALIGN_OUT_BOTTOM_LEFT, LV_ALIGN_OUT_BOTTOM_MID,
                                           LV_ALIGN_OUT_BOTTOM_RIGHT};
  static const int kHourShifts[] = {kChartPad - 8, 0, 0};
  for (int i = 0; i < 3; i++) {
    lv_obj_t* hours = label(layer, &lv_font_montserrat_14, colors::dim, kHourLabels[i]);
    lv_obj_align_to(hours, s_chart, kHourAligns[i], kHourShifts[i], -4);
  }

  s_estimate = label(layer, &lv_font_montserrat_20, colors::text);
  lv_obj_align(s_estimate, LV_ALIGN_TOP_MID, 0, 300);
  s_detail = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_detail, LV_ALIGN_TOP_MID, 0, 330);

  lv_obj_t* close = button(layer, LV_SYMBOL_CLOSE, colors::dim, 52, 52);
  lv_obj_align(close, LV_ALIGN_BOTTOM_MID, 0, -40);
  on_click(close, [] { close_overlay(battery_overlay); });
}

// The last 24 hours of the log on the chart: one point per 15 minutes, from the newest sample in it.
static void refresh_chart() {
  int32_t* battery_points = lv_chart_get_series_y_array(s_chart, s_battery_line);
  int32_t* charging_points = lv_chart_get_series_y_array(s_chart, s_charging_line);
  std::fill_n(battery_points, kChartPoints, LV_CHART_POINT_NONE);
  std::fill_n(charging_points, kChartPoints, LV_CHART_POINT_NONE);

  const pet::Time step = kChartStepMinutes * pet::kMinute;
  pet::Time first = now() - (kChartPoints - 1) * step;
  int last_index = -1;
  bool last_plugged = false;
  for (const hal::BatterySample& sample : s_history) {
    if (!sample.present || sample.time < first - step / 2) continue;
    int index = (int)((sample.time - first + step / 2) / step);
    if (index >= kChartPoints) continue;
    int32_t percent = std::clamp(sample.percent, 0, 100);
    (sample.plugged_in ? charging_points : battery_points)[index] = percent;
    // Where it was plugged in or out, start the new line from the last point so the two lines join.
    if (last_index >= 0 && last_index != index && sample.plugged_in != last_plugged && !sample.start) {
      int32_t* points = sample.plugged_in ? charging_points : battery_points;
      int32_t* other = last_plugged ? charging_points : battery_points;
      points[last_index] = other[last_index];
    }
    last_index = index;
    last_plugged = sample.plugged_in;
  }
  lv_chart_refresh(s_chart);
}

static void refresh_estimate(const hal::Battery& battery) {
  Drain drain = measure_drain(s_history);
  bool known = drain.hours_measured >= kMinHoursMeasured && drain.percent_per_hour > 0;
  int full_minutes = known ? (int)(100 * 60 / drain.percent_per_hour) : 0;

  if (!known) {
    set_text(s_estimate, battery.plugged_in ? "Charging" : "Working it out...");
    set_text(s_detail, "Use me on battery for an hour or more\nand I'll know how long a charge lasts");
    return;
  }
  if (battery.plugged_in) {
    set_text(s_estimate, "A full charge lasts %s", duration_text(full_minutes).c_str());
  } else {
    int left_minutes = (int)(std::clamp(battery.percent, 0, 100) * 60 / drain.percent_per_hour);
    int empty_minute = pet::minute_of_day(now()) + left_minutes;
    if (left_minutes < 24 * 60)
      set_text(s_estimate, "About %s left", duration_text(left_minutes).c_str());
    else
      set_text(s_estimate, "About %d days left", (left_minutes + 12 * 60) / (24 * 60));
    if (left_minutes < 24 * 60) {
      set_text(s_detail, "Empty around %s  -  uses %.1f%% an hour\nA full charge lasts %s",
               clock_text(empty_minute).c_str(), drain.percent_per_hour, duration_text(full_minutes).c_str());
      return;
    }
  }
  set_text(s_detail, "Uses %.1f%% an hour, measured over %s on battery", drain.percent_per_hour,
           duration_text((int)(drain.hours_measured * 60)).c_str());
}

static void refresh() {
  if (lv_tick_elaps(s_loaded_at) > kReloadMs) {
    s_history = hw().battery_history();
    s_loaded_at = lv_tick_get();
  }
  hal::Battery battery = hw().battery();
  int percent = std::clamp(battery.percent, 0, 100);
  if (battery.present) {
    set_text(s_percent, "%s %d%%", battery.plugged_in ? LV_SYMBOL_CHARGE : LV_SYMBOL_BATTERY_FULL, percent);
    set_text_color(s_percent, percent <= kBatteryLowPercent && !battery.plugged_in ? colors::alert : colors::text);
  } else {
    set_text(s_percent, "No battery");
    set_text_color(s_percent, colors::dim);
  }
  set_text(s_state, "%s", !battery.plugged_in ? "On battery" : percent >= 100 ? "Full" : "Charging");
  refresh_chart();
  refresh_estimate(battery);
}

// Read the log afresh every time it opens.
static void on_open() {
  s_history = hw().battery_history();
  s_loaded_at = lv_tick_get();
}

static void on_close() {
  s_history.clear();
  s_history.shrink_to_fit(); // give the memory back while closed
}

const Overlay battery_overlay = {
    .name = "Battery",
    .create = create,
    .refresh = refresh,
    .on_open = on_open,
    .on_close = on_close,
};

} // namespace ui
