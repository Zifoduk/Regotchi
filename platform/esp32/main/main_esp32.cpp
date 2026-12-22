// Waveshare ESP32-S3-Touch-AMOLED-1.75: the app on the real board.
//
// The board package (waveshare/esp32_s3_touch_amoled_1_75) brings up the CO5300 panel,
// the CST9217 touch and an LVGL task. This file adds the hal::Platform (clock, brightness,
// sound, saves, Wi-Fi), the IMU gestures, the picture turning to stay upright (board_display_turn.cpp) and a
// small USB serial console for testing:
//
//   time 2026-12-14 18:30[:05]   set the clock (tools/esp32.sh does this after flashing)
//   shake | facedown | pickup         fake a gesture
//   task | print | reset              same as the simulator's N, P and R keys
//   restore                           swap the game and the backup save (a save that couldn't be read)
//   imu                               stream accelerometer readings (send again to stop)
//   turn [on|off]                     the picture turning to stay upright: show the angle, or switch it
//   battery                           print what the power chip reports, and what turned the board on
//   batterylog [clear]                print the battery log as CSV (tools/esp32.sh batterylog saves it), or wipe it
//   calibrate                         lay it flat, screen up, keep still, then send (also in Settings)
//   upright                           hold it the way that should count as straight, then send (also in Settings)
//   upright DEG                       turn what counts as straight DEG degrees clockwise (e.g. upright 90)
//   vol 0..100                        speaker volume
//   perf                              print drawing speed once a second (send again to stop)
//   swipe left|right|up|down          change page as a swipe would
#include <cstdio>
#include <cstring>
#include <string>

#include "app.hpp"
#include "board_audio.hpp"
#include "board_battery_log.hpp"
#include "board_clock.hpp"
#include "board_display_turn.hpp"
#include "board_imu.hpp"
#include "board_power.hpp"
#include "board_wifi.hpp"
#include "bsp/esp-bsp.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace {

const char* const TAG = "main";
const char* const kNvsNamespace = "pet";
const char* const kNvsKey = "save";
const char* const kNvsBackupKey = "backup"; // a save this firmware couldn't read (see app_init)

// ------------------------------------------------------------------ platform

class BoardPlatform : public hal::Platform {
 public:
  pet::Time local_time() override { return board::clock_now(); }

  void set_brightness(uint8_t level) override {
    int percent = (level * 100 + 254) / 255; // round up so a dim level never becomes 0 (off)
    bsp_display_brightness_set(percent);
    board::display_turn_set_paused(percent == 0);
    board::battery_log_set_brightness(percent);
  }

  void set_screen_turning(bool on) override { board::display_turn_set_on(on); }

  hal::Calibration calibrate_motion() override { return board::imu_calibrate(); }
  hal::Calibration calibrate_upright() override { return board::imu_calibrate_upright(); }

  hal::Battery battery() override { return board::power_battery(); }
  std::vector<hal::BatterySample> battery_history() override { return board::battery_log_samples(); }

  bool has_wifi() override { return true; }
  hal::WifiStatus wifi_status() override { return board::wifi_status(); }
  void wifi_scan() override { board::wifi_scan(); }
  bool wifi_scanning() override { return board::wifi_scanning(); }
  std::vector<hal::WifiNetwork> wifi_networks() override { return board::wifi_networks(); }
  std::vector<std::string> wifi_remembered() override { return board::wifi_remembered(); }
  void wifi_join(const std::string& ssid, const std::string& password) override { board::wifi_join(ssid, password); }
  void wifi_connect(const std::string& ssid) override { board::wifi_connect(ssid); }
  void wifi_forget(const std::string& ssid) override { board::wifi_forget(ssid); }

  void tone(int freq_hz, int ms, int volume) override { board::audio_tone(freq_hz, ms, volume); }
  void play_clip(const int16_t* samples, size_t count, bool loop, int volume) override {
    board::audio_clip(samples, count, loop, volume);
  }
  void stop_clip() override { board::audio_clip_stop(); }

  // Speech to text has no backend on the device yet: the New task screen says it didn't catch that.

  bool load(std::string& out) override { return read_blob(kNvsKey, out); }
  bool save(const std::string& data) override { return write_blob(kNvsKey, data); }
  bool load_backup(std::string& out) override { return read_blob(kNvsBackupKey, out); }
  bool save_backup(const std::string& data) override { return write_blob(kNvsBackupKey, data); }

 private:
  static bool read_blob(const char* key, std::string& out) {
    nvs_handle_t h;
    if (nvs_open(kNvsNamespace, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = 0;
    bool ok = nvs_get_blob(h, key, nullptr, &len) == ESP_OK && len > 0;
    if (ok) {
      out.assign(len, '\0');
      ok = nvs_get_blob(h, key, out.data(), &len) == ESP_OK;
    }
    nvs_close(h);
    if (ok)
      ESP_LOGI(TAG, "loaded %s (%u bytes)", key, (unsigned)len);
    else
      ESP_LOGI(TAG, "no %s found", key);
    return ok;
  }

  static bool write_blob(const char* key, const std::string& data) {
    nvs_handle_t h;
    if (nvs_open(kNvsNamespace, NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, key, data.data(), data.size()) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (!ok) ESP_LOGE(TAG, "writing %s failed (%u bytes)", key, (unsigned)data.size());
    return ok;
  }
};

BoardPlatform g_platform;

// ------------------------------------------------------------------ motion

struct MotionEvent {
  hal::Motion m;
  uint32_t at_ms;
};
QueueHandle_t g_motion_queue;

uint32_t now_ms() {
  return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

void on_motion(hal::Motion m) { // IMU task
  MotionEvent e{m, now_ms()};
  xQueueSend(g_motion_queue, &e, 0);
}

void handle_motion() { // main loop, LVGL locked
  MotionEvent e;
  while (xQueueReceive(g_motion_queue, &e, 0) == pdTRUE) app_on_motion(e.m);
}

// ------------------------------------------------------------------ drawing speed (`perf`)

// Counts what LVGL draws: frames, how long each takes, and how much of that is spent waiting for
// the panel to take the previous strip. Printed once a second while `perf` is on.
struct Perf {
  bool on = false;
  int64_t frame_start = 0, wait_start = 0, window_start = 0;
  uint32_t frames = 0, pixels = 0;
  int64_t frame_us = 0, frame_max_us = 0, wait_us = 0;
} g_perf;

void perf_event(lv_event_t* e) {
  int64_t t = esp_timer_get_time();
  switch (lv_event_get_code(e)) {
  case LV_EVENT_RENDER_START:
    g_perf.frame_start = t;
    break;
  case LV_EVENT_RENDER_READY: {
    int64_t d = t - g_perf.frame_start;
    g_perf.frames++;
    g_perf.frame_us += d;
    if (d > g_perf.frame_max_us) g_perf.frame_max_us = d;
    break;
  }
  case LV_EVENT_FLUSH_START: {
    const lv_area_t* a = (const lv_area_t*)lv_event_get_param(e);
    g_perf.pixels += (uint32_t)lv_area_get_size(a);
    break;
  }
  case LV_EVENT_FLUSH_WAIT_START:
    g_perf.wait_start = t;
    break;
  case LV_EVENT_FLUSH_WAIT_FINISH:
    g_perf.wait_us += t - g_perf.wait_start;
    break;
  default:
    break;
  }
}

void perf_reset() {
  static bool registered = false;
  if (!registered) {
    lv_display_add_event_cb(lv_display_get_default(), perf_event, LV_EVENT_ALL, nullptr);
    registered = true;
  }
  g_perf = Perf{};
  g_perf.window_start = esp_timer_get_time();
}

void perf_report() { // main loop, LVGL locked
  if (!g_perf.on) return;
  int64_t t = esp_timer_get_time();
  if (t - g_perf.window_start < 1000000) return;
  uint32_t n = g_perf.frames ? g_perf.frames : 1;
  std::printf("[perf] %2u fps | frame avg %5.1f ms max %5.1f ms | waiting for panel %4.1f ms/frame | %6u px/frame\n",
              (unsigned)g_perf.frames, g_perf.frame_us / 1000.0 / n, g_perf.frame_max_us / 1000.0,
              g_perf.wait_us / 1000.0 / n, (unsigned)(g_perf.pixels / n));
  bool on = g_perf.on;
  g_perf = Perf{};
  g_perf.on = on;
  g_perf.window_start = t;
}

// The swipe row (src/ui/ui.cpp builds it as a tileview on the main screen).
void swipe(int dx, int dy) {
  lv_obj_t* screen = lv_screen_active();
  for (uint32_t i = 0; i < lv_obj_get_child_count(screen); i++) {
    lv_obj_t* tv = lv_obj_get_child(screen, (int32_t)i);
    if (!lv_obj_check_type(tv, &lv_tileview_class)) continue;
    lv_obj_t* tile = lv_tileview_get_tile_active(tv);
    int32_t col = lv_obj_get_x(tile) / lv_obj_get_width(tv) + dx;
    int32_t row = lv_obj_get_y(tile) / lv_obj_get_height(tv) + dy;
    if (col >= 0 && row >= 0) lv_tileview_set_tile_by_index(tv, (uint32_t)col, (uint32_t)row, LV_ANIM_ON);
    return;
  }
}

// ------------------------------------------------------------------ USB console

struct Command {
  char text[64];
};
QueueHandle_t g_command_queue;

void console_task(void*) {
  Command cmd{};
  size_t len = 0;
  for (;;) {
    char c;
    if (usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY) != 1) continue;
    if (c == '\r' || c == '\n') {
      if (len == 0) continue;
      cmd.text[len] = '\0';
      xQueueSend(g_command_queue, &cmd, pdMS_TO_TICKS(100));
      len = 0;
    } else if (len < sizeof cmd.text - 1) {
      cmd.text[len++] = c;
    }
  }
}

void console_start() {
  usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
  if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
    ESP_LOGW(TAG, "USB console input unavailable");
    return;
  }
  usb_serial_jtag_vfs_use_driver(); // printf goes through the same driver
  g_command_queue = xQueueCreate(4, sizeof(Command));
  xTaskCreate(console_task, "console", 3072, nullptr, 3, nullptr);
}

void print_help() {
  std::printf(
      "commands: time YYYY-MM-DD HH:MM[:SS] | shake | facedown | pickup | task | print | reset | restore | imu | "
      "calibrate | upright [DEG] | turn [on|off] | battery | batterylog [clear] | vol N | mem | perf | swipe "
      "left|right|up|down\n");
}

void run_command(const char* s) { // main loop, LVGL locked
  int y, mo, d, h, mi, sec = 0, v;
  if (std::sscanf(s, "time %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &sec) >= 5) {
    board::clock_set(pet::make_time(y, mo, d, h, mi) + sec);
  } else if (!std::strcmp(s, "shake") || !std::strcmp(s, "s")) {
    app_on_motion(hal::Motion::Shake);
  } else if (!std::strcmp(s, "facedown") || !std::strcmp(s, "f")) {
    app_on_motion(hal::Motion::FaceDown);
  } else if (!std::strcmp(s, "pickup") || !std::strcmp(s, "u")) {
    app_on_motion(hal::Motion::PickUp);
  } else if (!std::strcmp(s, "task") || !std::strcmp(s, "n")) {
    app_debug_add_sample_task();
  } else if (!std::strcmp(s, "print") || !std::strcmp(s, "p")) {
    app_debug_print_state();
  } else if (!std::strcmp(s, "reset")) {
    app_debug_reset();
  } else if (!std::strcmp(s, "restore")) {
    app_restore_backup();
  } else if (!std::strcmp(s, "calibrate")) {
    static const char* const kResult[] = {"calibrated", "failed: keep it flat and still for a second", "", "no IMU"};
    std::printf("[imu] %s\n", kResult[(int)board::imu_calibrate()]);
  } else if (std::sscanf(s, "upright %d", &v) == 1) {
    board::imu_turn_upright((float)v);
  } else if (!std::strcmp(s, "upright")) {
    static const char* const kResult[] = {"upright set", "failed: it was shaken", "failed: lying too flat", "no IMU"};
    std::printf("[imu] %s\n", kResult[(int)board::imu_calibrate_upright()]);
  } else if (!std::strcmp(s, "turn on") || !std::strcmp(s, "turn off")) {
    board::display_turn_set_on(!std::strcmp(s, "turn on"));
  } else if (!std::strcmp(s, "turn")) {
    std::printf("[turn] %s, showing %+.1f deg\n", board::display_turn_on() ? "on" : "off", board::display_turn_angle());
  } else if (!std::strcmp(s, "battery")) {
    hal::Battery battery = board::power_battery();
    if (battery.present)
      std::printf("[power] %d%%, %d mV%s\n", battery.percent, battery.millivolts,
                  battery.plugged_in ? ", plugged in" : "");
    else
      std::printf("[power] no battery%s\n", battery.plugged_in ? ", plugged in" : "");
    std::printf("[power] turned on by: %s\n", board::power_start_reason());
  } else if (!std::strcmp(s, "batterylog")) {
    board::battery_log_print();
  } else if (!std::strcmp(s, "batterylog clear")) {
    board::battery_log_clear();
  } else if (!std::strcmp(s, "imu")) {
    board::imu_set_debug(!board::imu_debug());
  } else if (std::sscanf(s, "vol %d", &v) == 1) {
    board::audio_set_volume(v);
  } else if (!std::strcmp(s, "perf")) {
    bool was_on = g_perf.on;
    perf_reset();
    g_perf.on = !was_on;
  } else if (!std::strcmp(s, "swipe left")) {
    swipe(1, 0); // finger moves left: the page to the right comes in
  } else if (!std::strcmp(s, "swipe right")) {
    swipe(-1, 0);
  } else if (!std::strcmp(s, "swipe up")) {
    swipe(0, 1);
  } else if (!std::strcmp(s, "swipe down")) {
    swipe(0, -1);
  } else if (!std::strcmp(s, "mem")) {
    // The display needs a free block of ~46 KB (DMA-capable internal RAM) for every frame it sends.
    std::printf("[mem] internal free %u (min %u, largest block %u), psram free %u\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  } else {
    print_help();
  }
}

void handle_commands() {
  if (!g_command_queue) return;
  Command cmd;
  while (xQueueReceive(g_command_queue, &cmd, 0) == pdTRUE) {
    std::printf("> %s\n", cmd.text);
    run_command(cmd.text);
  }
}

// When the internet time arrives, set the RTC from it (on the main task, like the `time` command).
void handle_time() {
  pet::Time t;
  if (board::wifi_take_time(t)) board::clock_set(t);
}

void init_nvs() {
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_LOGW(TAG, "NVS partition was reformatted; the save is lost");
    ESP_ERROR_CHECK(nvs_flash_erase());
    err = nvs_flash_init();
  }
  ESP_ERROR_CHECK(err);
}

} // namespace

extern "C" void app_main(void) {
  init_nvs();
  console_start();
  board::clock_init();
  board::power_init();
  board::battery_log_init();

  if (!bsp_display_start()) {
    ESP_LOGE(TAG, "display start failed");
    return;
  }
  board::audio_init();
  board::wifi_start(); // after the display, so the panel gets its internal RAM first

  bsp_display_lock(-1);
  board::display_turn_start(lv_display_get_default());
  app_init(g_platform);
  bsp_display_unlock();

  g_motion_queue = xQueueCreate(8, sizeof(MotionEvent));
  board::imu_start(on_motion);
  print_help();

  for (;;) {
    bsp_display_lock(-1);
    app_update(); // not app_loop(): the board package's LVGL task already runs LVGL (and draws)
    handle_motion();
    board::display_turn_update();
    handle_commands();
    handle_time();
    board::battery_log_update();
    perf_report();
    bsp_display_unlock();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
