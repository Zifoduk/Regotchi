// Waveshare ESP32-S3-Touch-AMOLED-1.75: the app on the real board.
//
// The board package (waveshare/esp32_s3_touch_amoled_1_75) brings up the CO5300 panel,
// the CST9217 touch and an LVGL task. This file adds the hal::Platform (clock, brightness,
// sound, saves), the IMU gestures and a small USB serial console for testing:
//
//   time 2026-12-14 18:30[:05]   set the clock (tools/esp32.sh does this after flashing)
//   shake | tap | facedown | pickup   fake a gesture
//   task | print | reset              same as the simulator's N, P and R keys
//   imu                               stream accelerometer readings (send again to stop)
//   calibrate                         lay it flat, screen up, keep still, then send (also in Settings)
//   vol 0..100                        speaker volume
//   wifi                              list remembered networks and whether we're connected
//   wifi add NAME PASSWORD            remember a network (the clock then sets itself)
//   wifi forget NAME                  forget a network
#include <cstdio>
#include <cstring>
#include <string>

#include "app.hpp"
#include "board_audio.hpp"
#include "board_clock.hpp"
#include "board_imu.hpp"
#include "board_wifi.hpp"
#include "bsp/esp-bsp.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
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

// ------------------------------------------------------------------ platform

class BoardPlatform : public hal::Platform {
 public:
  pet::Time local_time() override { return board::clock_now(); }

  void set_brightness(uint8_t level) override {
    int percent = (level * 100 + 254) / 255;  // round up so a dim level never becomes 0 (off)
    bsp_display_brightness_set(percent);
  }

  hal::Calibration calibrate_motion() override { return board::imu_calibrate(); }

  void tone(int freq_hz, int ms, int volume) override { board::audio_tone(freq_hz, ms, volume); }
  void play_clip(const int16_t* samples, size_t count, bool loop, int volume) override {
    board::audio_clip(samples, count, loop, volume);
  }
  void stop_clip() override { board::audio_clip_stop(); }

  // Speech to text has no backend on the device yet: the New task screen says it didn't catch that.

  bool load(std::string& out) override {
    nvs_handle_t h;
    if (nvs_open(kNvsNamespace, NVS_READONLY, &h) != ESP_OK) return false;
    size_t len = 0;
    bool ok = nvs_get_blob(h, kNvsKey, nullptr, &len) == ESP_OK && len > 0;
    if (ok) {
      out.assign(len, '\0');
      ok = nvs_get_blob(h, kNvsKey, out.data(), &len) == ESP_OK;
    }
    nvs_close(h);
    if (ok) ESP_LOGI(TAG, "loaded save (%u bytes)", (unsigned)len);
    else ESP_LOGI(TAG, "no save found");
    return ok;
  }

  bool save(const std::string& data) override {
    nvs_handle_t h;
    if (nvs_open(kNvsNamespace, NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, kNvsKey, data.data(), data.size()) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (!ok) ESP_LOGE(TAG, "save failed (%u bytes)", (unsigned)data.size());
    return ok;
  }
};

BoardPlatform g_platform;

// ------------------------------------------------------------------ motion

struct MotionEvent { hal::Motion m; uint32_t at_ms; };
QueueHandle_t g_motion_queue;

uint32_t now_ms() { return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS); }

void on_motion(hal::Motion m) {  // IMU task
  MotionEvent e{m, now_ms()};
  xQueueSend(g_motion_queue, &e, 0);
}

// Tapping the touchscreen also jolts the device. A desk tap is held back briefly and dropped
// if the screen was touched around the same moment.
constexpr uint32_t kTapHoldMs = 350, kTouchWindowMs = 300;
bool g_tap_pending = false;
uint32_t g_tap_at = 0;

void handle_motion() {  // main loop, LVGL locked
  MotionEvent e;
  while (xQueueReceive(g_motion_queue, &e, 0) == pdTRUE) {
    if (e.m == hal::Motion::DeskTap) {
      g_tap_pending = true;
      g_tap_at = e.at_ms;
    } else {
      app_on_motion(e.m);
    }
  }
  if (g_tap_pending && now_ms() - g_tap_at >= kTapHoldMs) {
    g_tap_pending = false;
    uint32_t idle = lv_display_get_inactive_time(nullptr);
    if (idle > (now_ms() - g_tap_at) + kTouchWindowMs) app_on_motion(hal::Motion::DeskTap);
    else ESP_LOGI(TAG, "desk tap ignored: the screen was touched");
  }
}

// ------------------------------------------------------------------ USB console

struct Command { char text[128]; };  // room for `wifi add`, a 32-character name and a 63-character password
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
  usb_serial_jtag_vfs_use_driver();  // printf goes through the same driver
  g_command_queue = xQueueCreate(4, sizeof(Command));
  xTaskCreate(console_task, "console", 3072, nullptr, 3, nullptr);
}

void print_help() {
  std::printf(
      "commands: time YYYY-MM-DD HH:MM[:SS] | shake | tap | facedown | pickup | task | print | reset | imu | calibrate | "
      "vol N | mem | wifi | wifi add NAME PASSWORD | wifi forget NAME\n");
}

void run_command(const char* s) {  // main loop, LVGL locked
  int y, mo, d, h, mi, sec = 0, v;
  if (std::sscanf(s, "time %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &sec) >= 5) {
    board::clock_set(pet::make_time(y, mo, d, h, mi) + sec);
  } else if (!std::strcmp(s, "shake") || !std::strcmp(s, "s")) {
    app_on_motion(hal::Motion::Shake);
  } else if (!std::strcmp(s, "tap") || !std::strcmp(s, "t")) {
    app_on_motion(hal::Motion::DeskTap);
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
  } else if (!std::strcmp(s, "calibrate")) {
    static const char* const kResult[] = {"calibrated", "failed: keep it flat and still for a second", "no IMU"};
    std::printf("[imu] %s\n", kResult[(int)board::imu_calibrate()]);
  } else if (!std::strcmp(s, "imu")) {
    board::imu_set_debug(!board::imu_debug());
  } else if (std::sscanf(s, "vol %d", &v) == 1) {
    board::audio_set_volume(v);
  } else if (!std::strcmp(s, "mem")) {
    std::printf("[mem] internal free %u (min %u), psram free %u\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  } else if (!std::strncmp(s, "wifi add ", 9)) {
    // The password is the last word, so network names may contain spaces.
    const char* last_space = std::strrchr(s + 9, ' ');
    bool ok = last_space && board::wifi_add(std::string(s + 9, last_space), last_space + 1);
    std::printf("[wifi] %s\n", ok ? "saved, connecting" : "usage: wifi add <network name> <password (8-63 long)>");
  } else if (!std::strncmp(s, "wifi forget ", 12)) {
    std::printf("[wifi] %s\n", board::wifi_forget(s + 12) ? "forgotten" : "not a remembered network");
  } else if (!std::strcmp(s, "wifi")) {
    board::wifi_print();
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

}  // namespace

extern "C" void app_main(void) {
  init_nvs();
  console_start();
  board::clock_init();

  if (!bsp_display_start()) {
    ESP_LOGE(TAG, "display start failed");
    return;
  }
  board::audio_init();
  board::wifi_start();  // after the display, so the panel gets its internal RAM first

  bsp_display_lock(-1);
  app_init(g_platform);
  bsp_display_unlock();

  g_motion_queue = xQueueCreate(8, sizeof(MotionEvent));
  board::imu_start(on_motion);
  print_help();

  for (;;) {
    bsp_display_lock(-1);
    app_loop();
    handle_motion();
    handle_commands();
    handle_time();
    bsp_display_unlock();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
