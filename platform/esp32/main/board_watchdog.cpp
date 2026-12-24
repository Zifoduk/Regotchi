// Freeze recovery, with ESP-IDF's task watchdog. It watches the main loop, and the idle task of each core (which never
// runs if some other task spins). LVGL has a task of its own, in the board package, so an LVGL timer gives a heartbeat
// and the main loop feeds the watchdog only while that beats. If the restart itself hangs, the watchdog's hardware
// resets the chip after twice the time.
#include "board_watchdog.hpp"

#include <atomic>
#include <cstdio>
#include <string>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "game/time_util.hpp"
#include "lvgl.h"

namespace board {
namespace {

const char* const TAG = "watchdog";
const char* const kRestartLog = "PET/RESTARTS.TXT";
// Long, because the main loop may rightly wait: writing an update keeps the storage task busy for 30 to 60 s, and once
// its queue of 32 jobs is full the main loop waits for it. A restart then would cut the update short.
constexpr uint32_t kFreezeSeconds = 60;
constexpr uint32_t kScreenStoppedSeconds = 10; // no heartbeat for this long: stop feeding the watchdog
constexpr uint32_t kBeatMs = 1000;

lv_timer_t* s_beat_timer = nullptr;
std::atomic<uint32_t> s_last_beat{0}; // seconds since start-up
std::atomic<bool> s_has_beaten{false};

uint32_t seconds_now() {
  return (uint32_t)(esp_timer_get_time() / 1000000);
}

void beat(lv_timer_t*) { // LVGL's task
  s_last_beat = seconds_now();
  s_has_beaten = true;
}

// What went wrong before this start, or nullptr for an ordinary one (power, an update, the USB port).
const char* bad_restart() {
  switch (esp_reset_reason()) {
  case ESP_RST_TASK_WDT:
  case ESP_RST_WDT:
    return "froze";
  case ESP_RST_INT_WDT:
    return "froze (interrupts)";
  case ESP_RST_PANIC:
    return "crashed";
  case ESP_RST_BROWNOUT:
    return "power dipped";
  default:
    return nullptr;
  }
}

} // namespace

void watchdog_start() {
  esp_task_wdt_config_t config = {};
  config.timeout_ms = kFreezeSeconds * 1000;
  config.idle_core_mask = (1 << portNUM_PROCESSORS) - 1;
  config.trigger_panic = true; // a panic prints where each task was, then restarts
  esp_err_t err = esp_task_wdt_reconfigure(&config);
  if (err == ESP_OK) err = esp_task_wdt_add(nullptr); // this task
  if (err != ESP_OK) ESP_LOGE(TAG, "no freeze recovery: %s", esp_err_to_name(err));
}

void watchdog_watch_screen() {
  s_last_beat = seconds_now();
  s_beat_timer = lv_timer_create(beat, kBeatMs, nullptr);
}

void watchdog_feed() {
  if (seconds_now() - s_last_beat < kScreenStoppedSeconds) esp_task_wdt_reset();
}

bool watchdog_screen_alive() {
  return s_has_beaten && seconds_now() - s_last_beat < kScreenStoppedSeconds;
}

void watchdog_report_restart(hal::Platform& platform) {
  const char* what = bad_restart();
  if (!what) return;
  pet::Time t = platform.local_time();
  int year, month, day;
  pet::date_of(t, year, month, day);
  int minute = pet::minute_of_day(t);
  char line[128];
  std::snprintf(line, sizeof line, "%04d-%02d-%02d %02d:%02d %s, restarted (reason %d, firmware %s)\n", year, month,
                day, minute / 60, minute % 60, what, (int)esp_reset_reason(), platform.firmware_version().c_str());
  std::printf("[watchdog] %s", line);
  if (const hal::CardFolder* card = platform.card())
    platform.run_storage_job([card, text = std::string(line)] { card->append(kRestartLog, text.data(), text.size()); });
}

void watchdog_test(bool screen) {
  std::printf("[watchdog] %s stopped: the restart should come in about %u s\n", screen ? "heartbeat" : "main loop",
              (unsigned)(kFreezeSeconds + (screen ? kScreenStoppedSeconds : 0)));
  if (screen) return lv_timer_pause(s_beat_timer);
  for (;;) vTaskDelay(pdMS_TO_TICKS(1000)); // LVGL stays locked, so the picture freezes too
}

} // namespace board
