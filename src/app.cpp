// The app: owns the one Game and connects it to the UI and the device.
//
//   app_init()  load the saved game (or start a new one), build the UI, start a 1-second timer
//   app_loop()  run LVGL (drawing, touches, timers), then app_update()
//   app_update() wake, dim or turn off the screen, go home when idle, save when needed
//
// Every second the timer calls game.tick() (new day, reminders, timers) and ui::update().
#include "app.hpp"

#include <algorithm>
#include <cstdio>

#include "game/game.hpp"
#include "lvgl.h"
#include "ui/ui.hpp"

static hal::Platform* s_hw = nullptr;
static pet::Game s_game;         // the one and only game
static uint32_t s_last_save = 0; // when we last saved (LVGL milliseconds)
static uint8_t s_brightness = 0; // what the screen is set to now
static bool s_face_down = false; // lying face down (the motion sensor said so): the screen is off
static uint32_t s_face_down_at = 0;

namespace balance = pet::balance;
static constexpr uint32_t kDimAfterMs = balance::kScreenDimAfterSec * 1000;
static constexpr uint32_t kHomeAfterMs = balance::kScreenHomeAfterSec * 1000;
static constexpr uint32_t kOffAfterMs = balance::kScreenOffAfterMin * 60 * 1000;
static constexpr uint32_t kSaveDebounceMs = 2000; // save at most every 2 s (flash wears out)

// Called by LVGL once a second.
static void tick_timer(lv_timer_t*) {
  s_game.tick(s_hw->local_time());
  ui::update();
}

void app_init(hal::Platform& platform) {
  s_hw = &platform;
  std::string data;
  bool loaded = platform.load(data);
  if (!(loaded && s_game.deserialize(data))) {
    // A save we can't read (from newer firmware, or damaged) is kept, not saved over: app_restore_backup() can
    // bring it back once the firmware can read it again.
    if (loaded && !data.empty()) {
      bool kept = platform.save_backup(data);
      std::printf("[app] could not read the save; %s\n", kept ? "kept it as the backup" : "keeping a backup failed");
    }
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

// Awake while in use, dimmed (the always-on face) when untouched for a while, and fully off when
// untouched for long at night or lying face down. The alarm and reminders wake it.
static ui::Screen choose_screen(uint32_t idle, bool night) {
  if (s_face_down || (night && idle > kOffAfterMs)) return ui::Screen::Off;
  if (idle > kDimAfterMs) return ui::Screen::Dimmed;
  return ui::Screen::Awake;
}

void app_update() {
  bool ringing = s_game.state.alarm.ringing;
  if (ringing) s_face_down = false; // the alarm lights the screen even face down
  // A touch since it was laid down means it is in use again (in case the sensor misses the pick-up).
  if (s_face_down && lv_display_get_inactive_time(nullptr) < lv_tick_elaps(s_face_down_at)) s_face_down = false;
  // The alarm and reminder pop-ups wake the screen as if it had been touched.
  bool wake = ui::take_wake_request();
  if ((ringing || wake) && !s_face_down) lv_display_trigger_activity(nullptr);

  uint32_t idle = lv_display_get_inactive_time(nullptr); // ms since the last touch (or wake-up)
  bool night = s_game.is_night(s_hw->local_time());
  ui::Screen screen = choose_screen(idle, night);
  ui::set_screen(screen);

  // Brightness: the Settings level while awake, full while the alarm rings, low while dimmed: a little brighter by
  // day, and very low in quiet hours (when the moon shows), so the always-on face doesn't light up a dark room.
  static const uint8_t kLevels[] = {100, 160, 210, 255}; // Settings > Brightness 1..4
  int setting = std::clamp(s_game.state.settings.brightness, 1, 4);
  uint8_t level = kLevels[setting - 1];
  if (ringing)
    level = 255;
  else if (screen == ui::Screen::Off)
    level = 0;
  else if (screen == ui::Screen::Dimmed)
    level = s_game.quiet_hours(s_hw->local_time()) ? balance::kScreenDimLevelNight : balance::kScreenDimLevelDay;
  if (screen == ui::Screen::Dimmed && s_game.state.pomodoro.phase != pet::PomodoroPhase::Off)
    level += balance::kScreenDimFocusBoost; // the busy / break sign stays readable across the room
  if (level != s_brightness) {
    s_brightness = level;
    s_hw->set_brightness(level);
  }
  if (idle > kHomeAfterMs) ui::go_resting(); // Home, or the Focus page's busy sign during a session

  // Settings > Turn screen. Told on the first loop, then whenever it changes.
  static int s_turning = -1; // -1 = not told yet
  int turning = s_game.state.settings.turn_screen ? 1 : 0;
  if (turning != s_turning) {
    s_turning = turning;
    s_hw->set_screen_turning(turning);
  }

  // Save soon after anything changes, but not on every single tap.
  if (s_game.needs_save && lv_tick_elaps(s_last_save) > kSaveDebounceMs) app_save_now();
}

void app_on_motion(hal::Motion m) {
  if (m == hal::Motion::FaceDown) {
    // Screen to the desk: turn it off. No wake-up, so a later touch can be told apart (see app_update).
    s_face_down = true;
    s_face_down_at = lv_tick_get();
  } else {
    s_face_down = false;
    lv_display_trigger_activity(nullptr);
  }
  ui::on_motion(m);
}

// ------------------------------------------------------------------ debug hooks

void app_debug_add_sample_task() {
  static const char* const kSamples[] = {"Call mum",         "Buy cat food", "Reply to emails",
                                         "Water the plants", "Book dentist", "Stretch for 5 minutes"};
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

void app_debug_ring_alarm() {
  pet::Time t = s_hw->local_time();
  s_game.set_alarm_days(0x7F); // every day
  s_game.set_alarm(true, pet::minute_of_day(t));
  std::printf("[debug] alarm set to ring now\n");
}

bool app_restore_backup() {
  std::string backup;
  if (!s_hw->load_backup(backup) || backup.empty()) {
    std::printf("[app] there is no backup\n");
    return false;
  }
  if (pet::Game check; !check.deserialize(backup)) {
    std::printf("[app] this firmware can't read the backup either\n");
    return false;
  }
  // A swap: the game you have becomes the backup first, so restoring again brings it back.
  if (!s_hw->save_backup(s_game.serialize())) {
    std::printf("[app] could not keep the current game as the backup, so nothing changed\n");
    return false;
  }
  s_game.deserialize(backup);
  app_save_now();
  std::printf("[app] restored the backup; the game you had is now the backup\n");
  ui::update();
  return true;
}

std::vector<std::string> app_debug_screens() {
  return ui::screen_names();
}

bool app_debug_show(const std::string& screen_name) {
  return ui::show_screen(screen_name);
}

void app_debug_print_state() {
  pet::Time t = s_hw->local_time();
  pet::Stats s = s_game.stats(t);
  pet::WeightInfo w = s_game.weight(t);
  static const char* const kMood[] = {"idle", "happy",   "active", "sleep",  "sad",
                                      "sick", "thirsty", "heavy",  "unwell", "restless"};
  int m = pet::minute_of_day(t);
  std::printf("[state] %02d:%02d day %d  mood=%s  hydration=%d energy=%d health=%d mood=%d\n"
              "        lv %d xp %d/%d coins %d bond %d  streak %d (freezes %d)  boss %d/%d\n"
              "        weight: latest %.1f avg7 %.1f goal %.1f stage %d->%d due=%d\n",
              m / 60, m % 60, pet::day_of(t), kMood[(int)s_game.mood(t)], s.hydration, s.energy, s.health, s.mood,
              s_game.state.level, s_game.state.xp, s_game.xp_for_next_level(), s_game.state.coins, s_game.state.bond,
              s_game.state.streaks.overall, s_game.state.streaks.freezes, s_game.state.boss.hp,
              s_game.state.boss.max_hp, w.latest, w.avg7, w.goal, w.shown_stage, w.target_stage, (int)w.weigh_in_due);
  std::fflush(stdout);
}
