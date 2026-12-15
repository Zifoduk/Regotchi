// The app: owns the one Game and connects it to the UI and the device.
//
//   app_init()  load the saved game (or start a new one), build the UI, start a 1-second timer
//   app_loop()  run LVGL (drawing, touches, timers), then app_update()
//   app_update() set the screen brightness, go home when idle, save when needed
//
// Every second the timer calls game.tick() (new day, reminders, timers) and ui::update().
#include "app.hpp"

#include <algorithm>
#include <cstdio>

#include "game/game.hpp"
#include "lvgl.h"
#include "ui/ui.hpp"

static hal::Platform* s_hw = nullptr;
static pet::Game s_game;          // the one and only game
static uint32_t s_last_save = 0;  // when we last saved (LVGL milliseconds)
static uint8_t s_brightness = 0;  // what the screen is set to now

static constexpr uint32_t kDimAfterMs = 20000;   // dim the panel after 20 s untouched
static constexpr uint32_t kHomeAfterMs = 60000;  // and go back to the cat after a minute
static constexpr uint32_t kSaveDebounceMs = 2000;  // save at most every 2 s (flash wears out)

// Called by LVGL once a second.
static void tick_timer(lv_timer_t*) {
  s_game.tick(s_hw->local_time());
  ui::update();
}

void app_init(hal::Platform& platform) {
  s_hw = &platform;
  std::string data;
  if (!(platform.load(data) && s_game.deserialize(data))) {
    s_game.new_game(platform.local_time());
    std::printf("[app] started a new game\n");
  }
  ui::init(&s_game, s_hw);
  s_game.tick(platform.local_time());
  ui::update();
  lv_timer_create(tick_timer, 1000, nullptr);
}

void app_save_now() {
  if (s_hw->save(s_game.serialize())) s_game.needs_save = false;
  s_last_save = lv_tick_get();
}

void app_loop() {
  lv_timer_handler();
  app_update();
}

void app_update() {
  // Brightness: the Settings level, full while the alarm rings, dimmed when nobody touches it.
  uint32_t idle = lv_display_get_inactive_time(nullptr);  // ms since the last touch
  bool night = s_game.is_night(s_hw->local_time());
  static const uint8_t kLevels[] = {100, 160, 210, 255};  // Settings > Brightness 1..4
  int setting = std::clamp(s_game.state.settings.brightness, 1, 4);
  uint8_t level = kLevels[setting - 1];
  if (s_game.state.alarm.ringing) level = 255;
  else if (idle > kDimAfterMs) level = night ? 16 : 70;  // AMOLED always-on: dim, never fully off
  if (level != s_brightness) {
    s_brightness = level;
    s_hw->set_brightness(level);
  }
  if (idle > kHomeAfterMs) ui::go_home();

  // Save soon after anything changes, but not on every single tap.
  if (s_game.needs_save && lv_tick_elaps(s_last_save) > kSaveDebounceMs) app_save_now();
}

void app_on_motion(hal::Motion m) {
  lv_display_trigger_activity(nullptr);
  ui::on_motion(m);
}

// ------------------------------------------------------------------ debug hooks

void app_debug_add_sample_task() {
  static const char* const kSamples[] = {"Call mum", "Buy cat food", "Reply to emails", "Water the plants",
                                         "Book dentist", "Stretch for 5 minutes"};
  static int n = 0;
  pet::Time t = s_hw->local_time();
  int due = (n % 2 == 0) ? pet::day_minute(t) + 30 : -1;
  s_game.add_task(kSamples[n % 6], pet::day_of(t), due);
  std::printf("[debug] added task \"%s\"\n", kSamples[n % 6]);
  n++;
  ui::update();
}

void app_debug_reset() {
  s_game.new_game(s_hw->local_time());
  app_save_now();
  std::printf("[debug] new game\n");
  ui::update();
}

void app_debug_print_state() {
  pet::Time t = s_hw->local_time();
  pet::Stats s = s_game.stats(t);
  pet::WeightInfo w = s_game.weight(t);
  static const char* const kMood[] = {"idle", "happy", "active", "sleep", "sad", "sick"};
  int m = pet::minute_of_day(t);
  std::printf(
      "[state] %02d:%02d day %d  mood=%s  hydration=%d energy=%d health=%d mood=%d\n"
      "        lv %d xp %d/%d coins %d bond %d  streak %d (freezes %d)  boss %d/%d\n"
      "        weight: latest %.1f avg7 %.1f goal %.1f stage %d->%d due=%d\n",
      m / 60, m % 60, pet::day_of(t), kMood[(int)s_game.mood(t)], s.hydration, s.energy, s.health, s.mood,
      s_game.state.level, s_game.state.xp, s_game.xp_for_next_level(), s_game.state.coins, s_game.state.bond,
      s_game.state.streaks.overall, s_game.state.streaks.freezes, s_game.state.boss.hp, s_game.state.boss.max_hp,
      w.latest, w.avg7,
      w.goal, w.shown_stage, w.target_stage, (int)w.weigh_in_due);
  std::fflush(stdout);
}
