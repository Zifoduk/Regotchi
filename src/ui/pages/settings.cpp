// Settings: a scrolling list of rows. The Guide (how everything works), daily goals, reminder times, the weight plan,
// away mode, and device options.
//
// Most rows are "stepper rows" (stepper_row() in widgets.hpp): a name on the left and  [-] value [+]  on the
// right. To add one: make a static SettingRow, create it in create() with stepper_row(), and set its value text
// in refresh().
#include <algorithm>
#include <functional>

#include "ui/page.hpp"
#include "ui/updates.hpp"

namespace ui {

namespace balance = pet::balance;

// ============================================================ Widgets
static lv_obj_t* s_list;
static lv_obj_t* s_plan_heading;
static SettingRow s_water, s_activity, s_vitamin;
static SettingRow s_weigh_in_time, s_activity_time;
static SettingRow s_goal, s_pace, s_target_date;
static lv_obj_t* s_plan_mode_button;
static lv_obj_t* s_plan_note;
static lv_obj_t* s_sound_switch;
static lv_obj_t* s_turn_switch;
static SettingRow s_volume[pet::KSoundGroupCount];
static SettingRow s_brightness, s_focus;
static lv_obj_t* s_wifi_button;
static lv_obj_t* s_update_button; // "Check now", or "Install" once an update is ready
static lv_obj_t* s_update_note;   // the version running, and how the last check went
static lv_obj_t* s_battery_row;   // only shown when the device has a battery
static lv_obj_t* s_battery_button;
static SettingRow s_away_days;  // how many days to go away for
static lv_obj_t* s_away_button; // "Go away" / "I'm back"
static lv_obj_t* s_away_note;

// ============================================================ Page state
static int s_away_pick = 3; // the days the next "Go away" asks for

static lv_obj_t* heading(const char* text) {
  lv_obj_t* h = label(s_list, &lv_font_montserrat_14, colors::dim, text);
  lv_obj_set_style_pad_top(h, 6, 0);
  return h;
}

static lv_obj_t* hint(const char* text) {
  return label(s_list, &lv_font_montserrat_14, colors::dim, text);
}

// The target date when none has been chosen yet: 12 weeks from today.
static int target_day_or_default() {
  int target = game().state.plan.target_day;
  return target >= 0 ? target : pet::day_of(now()) + 12 * 7;
}

// ============================================================ Away mode

static void toggle_away() {
  pet::Game& g = game();
  pet::Time t = now();
  if (g.away(pet::day_of(t))) {
    g.end_away(t);
    toast("Welcome back!");
  } else if (!g.start_away(s_away_pick, t)) {
    toast("No away days left this year");
  }
}

// ============================================================ Motion sensor calibration
// Measured a moment after the tap, so the jolt of the finger has died away.
static const uint32_t kCalibrateDelayMs = 2000;
static bool s_calibrating = false;

static void calibrate_now(lv_timer_t*) {
  s_calibrating = false;
  switch (hw().calibrate_motion()) {
  case hal::Calibration::Ok:
    update();
    toast("Motion sensor calibrated");
    sound("ok");
    break;
  case hal::Calibration::NotStill:
  case hal::Calibration::NotUpright: // only Set upright gives this
    toast("I moved - lay me flat and try again");
    break;
  case hal::Calibration::NoSensor:
    toast("No motion sensor found");
    break;
  }
}

static void set_upright_now(lv_timer_t*) {
  s_calibrating = false;
  switch (hw().calibrate_upright()) {
  case hal::Calibration::Ok:
    toast("This way up from now on");
    sound("ok");
    break;
  case hal::Calibration::NotStill:
    toast("I was shaken - hold me still and try again");
    break;
  case hal::Calibration::NotUpright:
    toast("Stand me up on my edge and try again");
    break;
  case hal::Calibration::NoSensor:
    toast("No motion sensor found");
    break;
  }
}

static void start_set_upright() {
  if (s_calibrating) return;
  s_calibrating = true;
  toast("Hold me straight and keep still...");
  lv_timer_t* timer = lv_timer_create(set_upright_now, kCalibrateDelayMs, nullptr);
  lv_timer_set_repeat_count(timer, 1); // run once
}

static void start_calibration() {
  if (s_calibrating) return;
  s_calibrating = true;
  toast("Lay me flat, screen up, and keep still...");
  lv_timer_t* timer = lv_timer_create(calibrate_now, kCalibrateDelayMs, nullptr);
  lv_timer_set_repeat_count(timer, 1); // run once
}

// ============================================================ Build

static void create(lv_obj_t* tile) {
  // A vertical list that scrolls up and down; swiping sideways still changes page.
  s_list = lv_obj_create(tile);
  lv_obj_remove_style_all(s_list);
  lv_obj_set_size(s_list, kScreen, kScreen);
  lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_top(s_list, 44, 0);
  lv_obj_set_style_pad_bottom(s_list, 90, 0);
  lv_obj_set_style_pad_row(s_list, 8, 0);
  lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);

  lv_obj_t* title = label(s_list, &lv_font_montserrat_20, colors::pink, "Settings");
  lv_obj_set_style_pad_bottom(title, 10, 0);

  lv_obj_t* guide = button(s_list, "Guide: how things work", colors::gold, 240, 44);
  on_click(guide, [] { open_overlay(guide_overlay); });

  // ---- Daily goals
  heading("Daily goals");
  s_water = stepper_row(s_list, "Water", 1, [](int step) { game().set_water_goal(game().state.water_goal + step); });
  s_activity = stepper_row(s_list, "Activity", balance::kActivityGoalStep,
                           [](int step) { game().set_activity_goal(game().state.activity_goal + step); });
  s_vitamin = stepper_row(s_list, "Vitamins at", balance::kVitaminStepMin, [](int step) {
    if (game().state.vitamins.empty()) return;
    game().set_vitamin_minute(0, game().state.vitamins[0].minute + step);
  });

  // ---- Reminders
  heading("Reminders");
  s_weigh_in_time = stepper_row(s_list, "Weigh-in at", balance::kReminderStepMin,
                                [](int step) { game().set_weigh_in_minute(game().state.weigh_in_minute + step); });
  s_activity_time = stepper_row(s_list, "Activity at", balance::kReminderStepMin,
                                [](int step) { game().set_activity_minute(game().state.activity_minute + step); });
  hint(format("Water: every hour from %s until the goal is met\nQuiet %s - %s: only the alarm sounds",
              clock_text(balance::kWaterReminderStartMin).c_str(), clock_text(balance::kQuietStartMin).c_str(),
              clock_text(balance::kQuietEndMin).c_str())
           .c_str());

  // ---- Weight plan
  s_plan_heading = heading("Weight plan");
  s_goal = stepper_row(s_list, "Goal", 1, [](int step) {
    if (game().state.weights.empty()) {
      toast("Your goal is set from your first weigh-in");
      return;
    }
    game().set_weight_goal(game().state.goal_kg + step * 0.5f, now());
  });
  lv_obj_t* mode_row = plain_row(s_list, "Plan by");
  s_plan_mode_button = button(mode_row, "", colors::accent, 150, 36);
  lv_obj_align(s_plan_mode_button, LV_ALIGN_RIGHT_MID, 0, 0);
  on_click(s_plan_mode_button, [] {
    bool pace_mode = game().state.plan.mode == pet::PlanMode::Pace;
    game().set_plan_mode(pace_mode ? pet::PlanMode::TargetDate : pet::PlanMode::Pace, now());
  });
  s_pace = stepper_row(s_list, "Pace", 1, [](int step) {
    float pace = game().state.plan.pace > 0 ? game().state.plan.pace : balance::kDefaultPaceKgWeek;
    game().set_plan_pace(pace + step * 0.1f, now());
  });
  s_target_date = stepper_row(s_list, "Reach goal", 7,
                              [](int days) { game().set_plan_target_day(target_day_or_default() + days, now()); });
  s_plan_note = hint("");

  // ---- Away mode
  heading("Away");
  s_away_days = stepper_row(s_list, "Away for", 1, [](int step) {
    s_away_pick = std::clamp(s_away_pick + step, 1, std::max(1, game().away_days_left(now())));
  });
  lv_obj_t* away_row = plain_row(s_list, "Away mode");
  s_away_button = button(away_row, "", colors::accent, 150, 36);
  lv_obj_align(s_away_button, LV_ALIGN_RIGHT_MID, 0, 0);
  on_click(s_away_button, toggle_away);
  s_away_note = hint("");

  // ---- Device
  heading("Sound");
  lv_obj_t* sound_row = plain_row(s_list, "Sound");
  s_sound_switch = make_switch(sound_row);
  lv_obj_align(s_sound_switch, LV_ALIGN_RIGHT_MID, 0, 0);
  on_toggle(s_sound_switch, [](bool on) { game().set_sound(on); });
  static const char* const kVolumeNames[] = {"Alarm", "Touch", "Effects", "Reminders"};
  for (int g = 0; g < pet::KSoundGroupCount; g++) {
    pet::SoundGroup group = (pet::SoundGroup)g;
    s_volume[g] = stepper_row(s_list, kVolumeNames[g], balance::kVolumeStep, [group](int step) {
      game().set_volume(group, game().state.settings.volume[group] + step);
      preview_sound(group);
    });
  }

  // ---- Device
  heading("Device");
  s_brightness = stepper_row(s_list, "Brightness", 1,
                             [](int step) { game().set_brightness(game().state.settings.brightness + step); });
  lv_obj_t* turn_row = plain_row(s_list, "Turn screen");
  s_turn_switch = make_switch(turn_row);
  lv_obj_align(s_turn_switch, LV_ALIGN_RIGHT_MID, 0, 0);
  on_toggle(s_turn_switch, [](bool on) { game().set_turn_screen(on); });
  hint("Stays upright whichever way you hold me");
  lv_obj_t* upright = button(s_list, "Set upright", colors::accent, 220, 44);
  on_click(upright, start_set_upright);
  hint("Tap, then hold me the way that looks straight");
  s_focus = stepper_row(s_list, "Expedition", balance::kFocusStep,
                        [](int step) { game().set_focus_minutes(game().state.settings.focus_minutes + step); });
  hint("Exercise this long and the cat brings back loot");
  if (hw().has_wifi()) {
    lv_obj_t* wifi_row = plain_row(s_list, "Wi-Fi");
    s_wifi_button = button(wifi_row, "", colors::accent, 170, 36);
    lv_obj_align(s_wifi_button, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_label_set_long_mode(button_label(s_wifi_button), LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(button_label(s_wifi_button), 150);
    lv_obj_set_style_text_align(button_label(s_wifi_button), LV_TEXT_ALIGN_CENTER, 0);
    on_click(s_wifi_button, [] { open_overlay(wifi_overlay); });
    hint("On Wi-Fi, I set my clock from the internet");

    lv_obj_t* update_row = plain_row(s_list, "Updates");
    s_update_button = button(update_row, "", colors::accent, 170, 36);
    lv_obj_align(s_update_button, LV_ALIGN_RIGHT_MID, 0, 0);
    on_click(s_update_button, [] {
      if (updates::offered())
        open_overlay(update_overlay);
      else
        updates::check_now();
    });
    s_update_note = hint("");
    lv_obj_set_width(s_update_note, 300);
    lv_label_set_long_mode(s_update_note, LV_LABEL_LONG_WRAP);
  }
  s_battery_row = plain_row(s_list, "Battery");
  s_battery_button = button(s_battery_row, "", colors::accent, 170, 36);
  lv_obj_align(s_battery_button, LV_ALIGN_RIGHT_MID, 0, 0);
  on_click(s_battery_button, [] { open_overlay(battery_overlay); });
  lv_obj_t* calibrate = button(s_list, "Calibrate motion", colors::accent, 220, 44);
  on_click(calibrate, start_calibration);
  hint("Lay me flat, screen up, then tap");

  lv_obj_t* reset = button(s_list, "Hold to reset game", colors::alert, 220, 44);
  lv_obj_set_style_margin_top(reset, 14, 0);
  on_hold(reset, "Hold to start over with a new kitten", [] {
    game().new_game(now());
    toast("A new kitten has arrived");
    go_home();
  });
}

// ============================================================ Refresh

static void refresh_plan() {
  const pet::State& s = game().state;
  pet::PlanInfo plan = game().plan(now());
  if (s.weights.empty())
    set_text(s_goal.value, "After 1st\nweigh-in");
  else
    set_text(s_goal.value, "%.1f kg", s.goal_kg);

  bool pace_mode = s.plan.mode == pet::PlanMode::Pace;
  set_text(button_label(s_plan_mode_button), pace_mode ? "Weekly pace" : "Target date");
  show(s_pace.row, pace_mode);
  show(s_target_date.row, !pace_mode);
  set_text(s_pace.value, "%.1f kg/wk", s.plan.pace);
  set_text(s_target_date.value, "%s", date_text(target_day_or_default()).c_str());

  set_text_color(s_plan_note, colors::dim);
  if (!plan.active) {
    set_text(s_plan_note, "The plan starts at your first weigh-in");
  } else if (pace_mode) {
    set_text(s_plan_note, "Goal reached around %s", date_text(plan.goal_day).c_str());
  } else if (plan.capped) {
    set_text(s_plan_note, "Too fast: capped at %.1f kg/wk, done by %s", plan.pace, date_text(plan.goal_day).c_str());
    set_text_color(s_plan_note, colors::gold);
  } else {
    set_text(s_plan_note, "That needs %.1f kg a week", plan.pace);
  }
}

static void refresh_away() {
  pet::Game& g = game();
  pet::Time t = now();
  int left = g.away_days_left(t);
  bool away = g.away(pet::day_of(t));
  s_away_pick = std::clamp(s_away_pick, 1, std::max(1, left));
  show(s_away_days.row, !away);
  set_text(s_away_days.value, "%d day%s", s_away_pick, s_away_pick == 1 ? "" : "s");
  set_text(button_label(s_away_button), away ? "I'm back" : "Go away");
  if (away)
    set_text(s_away_note, "Away until %s: food, quests and streaks wait", date_text(g.state.away.until).c_str());
  else
    set_text(s_away_note, "%d day%s left this year. Food, quests\nand streaks wait while you are away", left,
             left == 1 ? "" : "s");
}

static void refresh() {
  const pet::State& s = game().state;
  set_text(s_water.value, "%d glasses", s.water_goal);
  set_text(s_activity.value, "%d min", s.activity_goal);
  set_text(s_vitamin.value, "%s", s.vitamins.empty() ? "-" : clock_text(s.vitamins[0].minute).c_str());
  set_text(s_weigh_in_time.value, "%s", clock_text(s.weigh_in_minute).c_str());
  set_text(s_activity_time.value, "%s", clock_text(s.activity_minute).c_str());
  refresh_plan();
  set_switch(s_sound_switch, s.settings.sound);
  set_switch(s_turn_switch, s.settings.turn_screen);
  set_text(s_brightness.value, "%d / %d", s.settings.brightness, balance::kBrightnessLevels);
  set_text(s_focus.value, "%d min", s.settings.focus_minutes);
  refresh_away();
  if (s_wifi_button) {
    hal::WifiStatus wifi = hw().wifi_status();
    if (wifi.connected)
      set_text(button_label(s_wifi_button), "%s", wifi.ssid.c_str());
    else
      set_text(button_label(s_wifi_button), wifi.connecting ? "Connecting..." : "Set up");
    // Updates: the server is set from the console (`update server URL`); without one there is nothing to check.
    bool ready = updates::offered() != nullptr, server = !updates::server().empty();
    show(s_update_button, ready || server);
    set_text(button_label(s_update_button), ready ? "Install" : "Check now");
    set_text(s_update_note, "Version %s. %s", hw().firmware_version().c_str(), updates::status_text().c_str());
  }
  hal::Battery battery = hw().battery();
  show(s_battery_row, battery.present);
  set_text(button_label(s_battery_button), "%s %d%%  " LV_SYMBOL_RIGHT,
           battery.plugged_in ? LV_SYMBOL_CHARGE : LV_SYMBOL_BATTERY_FULL, std::clamp(battery.percent, 0, 100));
  for (int g = 0; g < pet::KSoundGroupCount; g++) {
    int v = s.settings.volume[g];
    if (v == 0)
      set_text(s_volume[g].value, "off");
    else
      set_text(s_volume[g].value, "%d%%", v);
  }
}

// Used by the Weight plan page's "Change plan" button.
void settings_scroll_to_plan() {
  lv_obj_update_layout(s_list); // make sure the rows have their final positions
  lv_obj_scroll_to_y(s_list, lv_obj_get_y(s_plan_heading) - 70, LV_ANIM_OFF);
}

const Page settings_page = {
    .name = "Settings",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
