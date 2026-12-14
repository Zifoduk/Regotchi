#include "app.hpp"

#include <cstdio>

#include "core/game.hpp"
#include "lvgl.h"
#include "ui/ui.hpp"

static hal::Platform* s_hw = nullptr;
static pet::Game s_game;
static uint32_t s_last_save = 0;
static uint8_t s_brightness = 0;

static constexpr uint32_t kDimAfterMs = 20000;   // dim the panel after 20 s untouched
static constexpr uint32_t kHomeAfterMs = 60000;  // and go back to the cat after a minute
static constexpr uint32_t kSaveDebounceMs = 2000;

static void tick_timer(lv_timer_t*) {
  s_game.tick(s_hw->local_time());
  ui::pump();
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
  ui::pump();
  lv_timer_create(tick_timer, 1000, nullptr);
}

void app_save_now() {
  if (s_hw->save(s_game.serialize())) s_game.dirty = false;
  s_last_save = lv_tick_get();
}

void app_loop() {
  lv_timer_handler();

  uint32_t idle = lv_display_get_inactive_time(nullptr);
  bool night = s_game.is_night(s_hw->local_time());
  static const uint8_t kLevels[] = {100, 160, 210, 255};  // Settings > Brightness 1..4
  int setting = s_game.st.settings.brightness;
  uint8_t level = kLevels[(setting < 1 ? 1 : setting > 4 ? 4 : setting) - 1];
  if (s_game.st.alarm.ringing) level = 255;
  else if (idle > kDimAfterMs) level = night ? 16 : 70;  // AMOLED always-on: dim, never fully off
  if (level != s_brightness) {
    s_brightness = level;
    s_hw->set_brightness(level);
  }
  if (idle > kHomeAfterMs) ui::go_home();

  if (s_game.dirty && lv_tick_elaps(s_last_save) > kSaveDebounceMs) app_save_now();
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
  ui::pump();
}

void app_debug_reset() {
  s_game.new_game(s_hw->local_time());
  app_save_now();
  std::printf("[debug] new game\n");
  ui::pump();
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
      s_game.st.level, s_game.st.xp, s_game.xp_for_next_level(), s_game.st.coins, s_game.st.bond,
      s_game.st.streaks.overall, s_game.st.streaks.freezes, s_game.st.boss.hp, s_game.st.boss.max_hp, w.latest, w.avg7,
      w.goal, w.shown_stage, w.target_stage, (int)w.weigh_in_due);
  std::fflush(stdout);
}
