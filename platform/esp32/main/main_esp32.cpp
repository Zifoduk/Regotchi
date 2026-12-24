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
//   turn DEG                          hold the picture at an angle, to measure drawing there (turn on/off ends it)
//   battery                           print what the power chip reports, and what turned the board on
//   batterylog [clear]                print the battery log as CSV (tools/esp32.sh batterylog saves it), or wipe it
//   calibrate                         lay it flat, screen up, keep still, then send (also in Settings)
//   upright                           hold it the way that should count as straight, then send (also in Settings)
//   upright DEG                       turn what counts as straight DEG degrees clockwise (e.g. upright 90)
//   vol 0..100                        speaker volume
//   voice                             speech to text: which server and model, and whether a key is set
//   voice server URL | key KEY | model NAME      set them (kept in flash; none clears one)
//   voice test                        record 4 seconds, send them and print what was heard
//   mem                               free internal RAM and PSRAM, and their largest blocks
//   perf                              print drawing speed once a second (send again to stop)
//   save                              time a save (writes a copy of it, then deletes the copy)
//   sd                                the memory card: size, free space, and a read and write speed test
//   assets                            the art: the pack on the memory card, what is loaded, how fast
//   update                            the firmware running, its app slot and state, and the download
//   update get URL                    download the update in that server folder onto the card over Wi-Fi
//                                     (tools/esp32.sh serve), then offer it as one found at start-up
//   update install                    apply the update offered, as the Update overlay's button does
//   update server URL|none            the server the device checks by itself (once a day), kept on the card
//   update check                      check that server now, as Settings' "Check now" does
//   update copy                       test the update machinery: copy this firmware to the other slot, start it
//   freeze [screen]                   stop the main loop (or the screen's heartbeat), to test that the board restarts
//                                     by itself (board_watchdog.cpp)
//   show NAME                         go to a page or open an overlay, as the simulator's `screen` does
//   swipe left|right|up|down          change page as a swipe would (console commands don't count as touches:
//                                     send pickup first, or the screen dims and goes back to Home)
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>

#include "app.hpp"
#include "board_audio.hpp"
#include "board_battery_log.hpp"
#include "board_card.hpp"
#include "board_clock.hpp"
#include "board_display_turn.hpp"
#include "board_imu.hpp"
#include "board_power.hpp"
#include "board_voice.hpp"
#include "board_watchdog.hpp"
#include "board_wifi.hpp"
#include "bsp/esp-bsp.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "game/state.hpp"
#include "lvgl.h"
#include "nvs.h"
#include "nvs_flash.h"

size_t lvgl_memory_bytes(); // board_lvgl_memory.cpp: LVGL's memory now,
size_t lvgl_memory_peak();  // and the most since the last call

namespace {

const char* const TAG = "main";
const char* const kNvsNamespace = "pet";
const char* const kNvsKey = "save";
const char* const kNvsBackupKey = "backup"; // a save this firmware couldn't read (see app_init)
constexpr int kDrawBufferRows = 24; // rows in each of LVGL's two strip buffers (even: the panel wants even areas)
const char* const kNvsTestKey = "savetest"; // the `save` console command's timing copy, deleted straight after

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

  std::string speech_problem() override { return board::voice_problem(); }
  void speech_begin() override { board::voice_begin(); }
  void speech_end() override { board::voice_end(); }
  void speech_cancel() override { board::voice_cancel(); }
  hal::SpeechStatus speech_status() override { return board::voice_status(); }

  const hal::CardFolder* card() override { return board::card(); }
  hal::CardSpace card_space() override { return board::card_space(); }
  void run_storage_job(std::function<void()> job) override { board::card_run_job(std::move(job)); }
  bool run_network_job(std::function<void()> job) override { return board::network_run_job(std::move(job)); }
  bool http_get(const std::string& url, uint64_t from, const std::function<bool(const uint8_t*, size_t)>& piece,
                std::string& why) override {
    return board::wifi_http_get(url, from, piece, why);
  }

  // Updates: the new firmware goes into the app slot that isn't running (esp_ota), erased as it is written.
  std::string firmware_version() override { return esp_app_get_description()->version; }
  bool firmware_begin(size_t bytes) override {
    update_slot_ = esp_ota_get_next_update_partition(nullptr);
    if (!update_slot_ || bytes > update_slot_->size) return false;
    return esp_ota_begin(update_slot_, OTA_WITH_SEQUENTIAL_WRITES, &update_) == ESP_OK;
  }
  bool firmware_write(const void* data, size_t bytes) override { return esp_ota_write(update_, data, bytes) == ESP_OK; }
  bool firmware_finish() override {
    esp_ota_handle_t update = update_;
    update_ = 0; // esp_ota_end() lets go of it, whatever it says
    return esp_ota_end(update) == ESP_OK && esp_ota_set_boot_partition(update_slot_) == ESP_OK;
  }
  void firmware_abort() override {
    if (update_) esp_ota_abort(update_);
    update_ = 0;
  }
  void restart() override { esp_restart(); }
  bool firmware_on_trial() override {
    esp_ota_img_states_t state;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
  }
  std::string firmware_failed_version() override {
    const esp_partition_t* failed = esp_ota_get_last_invalid_partition();
    esp_app_desc_t about;
    if (!failed || esp_ota_get_partition_description(failed, &about) != ESP_OK) return "";
    return about.version;
  }

  bool load(std::string& out) override { return read_blob(kNvsKey, out); }
  bool save(const std::string& data) override { return write_blob(kNvsKey, data); }
  bool load_backup(std::string& out) override { return read_blob(kNvsBackupKey, out); }
  bool save_backup(const std::string& data) override { return write_blob(kNvsBackupKey, data); }

 private:
  const esp_partition_t* update_slot_ = nullptr;
  esp_ota_handle_t update_ = 0;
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

// Counts what LVGL draws: frames, how long each takes, how much of that is spent handing strips over to be sent
// (the flush: byte swapping, the screen turn and starting the transfer), and how much waiting for the panel to take
// the previous strip. Printed once a second while `perf` is on.
struct Perf {
  bool on = false;
  int64_t frame_start = 0, flush_start = 0, wait_start = 0, window_start = 0;
  uint32_t frames = 0, pixels = 0;
  int64_t frame_us = 0, frame_max_us = 0, flush_us = 0, wait_us = 0;
  uint16_t each_ms[24] = {};                        // the first frames of the second, one by one
  int64_t mark = 0, strip_us = 0, strip_max_us = 0; // LVGL's time drawing each strip, before its flush
  uint32_t strips = 0;
} g_perf;

// `open NAME`: how long a page or overlay takes to show. From the call that opens it to the end of the first frame
// drawn after it, and for a page (which slides in) to the end of the last frame of the slide.
struct OpenTiming {
  bool active = false;
  std::string name;
  int64_t start = 0, called = 0, first = 0, last = 0;
  uint32_t frames = 0;
} g_open;

void perf_event(lv_event_t* e) {
  int64_t t = esp_timer_get_time();
  if (g_open.active && lv_event_get_code(e) == LV_EVENT_RENDER_READY) {
    if (!g_open.first) g_open.first = t;
    g_open.last = t;
    g_open.frames++;
  }
  switch (lv_event_get_code(e)) {
  case LV_EVENT_RENDER_START:
    g_perf.frame_start = t;
    g_perf.mark = t;
    break;
  case LV_EVENT_RENDER_READY: {
    int64_t d = t - g_perf.frame_start;
    if (g_perf.frames < std::size(g_perf.each_ms)) g_perf.each_ms[g_perf.frames] = (uint16_t)(d / 1000);
    g_perf.frames++;
    g_perf.frame_us += d;
    if (d > g_perf.frame_max_us) g_perf.frame_max_us = d;
    break;
  }
  case LV_EVENT_FLUSH_START: {
    const lv_area_t* a = (const lv_area_t*)lv_event_get_param(e);
    g_perf.pixels += (uint32_t)lv_area_get_size(a);
    g_perf.flush_start = t;
    g_perf.strips++;
    g_perf.strip_us += t - g_perf.mark;
    g_perf.strip_max_us = std::max(g_perf.strip_max_us, t - g_perf.mark);
    break;
  }
  case LV_EVENT_FLUSH_FINISH:
    g_perf.flush_us += t - g_perf.flush_start;
    g_perf.mark = t;
    break;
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

void perf_listen();

void perf_reset() {
  perf_listen();
  g_perf = Perf{};
  g_perf.window_start = esp_timer_get_time();
}

void perf_listen() {
  static bool registered = false;
  if (registered) return;
  lv_display_add_event_cb(lv_display_get_default(), perf_event, LV_EVENT_ALL, nullptr);
  registered = true;
}

void open_timed(const char* name) { // main loop, LVGL locked
  perf_listen();
  g_open = OpenTiming{};
  g_open.name = name;
  g_open.start = esp_timer_get_time();
  if (!app_debug_show(name)) {
    g_open.active = false;
    return (void)std::printf("[open] no screen called '%s'\n", name);
  }
  g_open.called = esp_timer_get_time();
  g_open.active = true;
}

// Once no frame has been drawn for 300 ms (or after 3 s), the opening is over.
void open_report() { // main loop, LVGL locked
  if (!g_open.active) return;
  int64_t t = esp_timer_get_time();
  bool quiet = g_open.last && t - g_open.last > 300000;
  if (!quiet && t - g_open.start < 3000000) return;
  g_open.active = false;
  auto ms = [](int64_t from, int64_t to) { return to > from ? (to - from) / 1000.0 : 0.0; };
  std::printf("[open] %s: opening call %.1f ms, first frame done at %.1f ms, last at %.1f ms (%u frames)\n",
              g_open.name.c_str(), ms(g_open.start, g_open.called), ms(g_open.start, g_open.first),
              ms(g_open.start, g_open.last), (unsigned)g_open.frames);
}

void perf_report() { // main loop, LVGL locked
  open_report();
  if (!g_perf.on) return;
  int64_t t = esp_timer_get_time();
  if (t - g_perf.window_start < 1000000) return;
  uint32_t n = g_perf.frames ? g_perf.frames : 1;
  std::printf("[perf] %2u fps | frame avg %5.1f ms max %5.1f ms | flush %4.1f ms/frame | waiting for panel %4.1f "
              "ms/frame | %6u px/frame\n",
              (unsigned)g_perf.frames, g_perf.frame_us / 1000.0 / n, g_perf.frame_max_us / 1000.0,
              g_perf.flush_us / 1000.0 / n, g_perf.wait_us / 1000.0 / n, (unsigned)(g_perf.pixels / n));
  if (g_perf.strips)
    std::printf("[perf] %u strips, drawing each: avg %.1f ms, max %.1f ms\n", (unsigned)g_perf.strips,
                g_perf.strip_us / 1000.0 / g_perf.strips, g_perf.strip_max_us / 1000.0);
  if (g_perf.frames > 1) {
    std::printf("[perf] frames (ms):");
    for (uint32_t i = 0; i < std::min<uint32_t>(g_perf.frames, std::size(g_perf.each_ms)); i++)
      std::printf(" %u", (unsigned)g_perf.each_ms[i]);
    std::printf("\n");
  }
  bool on = g_perf.on;
  g_perf = Perf{};
  g_perf.on = on;
  g_perf.window_start = t;
}

// `save`: how long a save takes. It runs with the LVGL lock held, so nothing is drawn meanwhile. NVS skips a write
// whose data hasn't changed, so this writes a copy of the save (the same size) under a scratch key, then deletes it.
void save_speed_test() { // main loop, LVGL locked
  std::string data;
  if (!g_platform.load(data)) {
    std::printf("[save] no save to copy\n");
    return;
  }
  nvs_handle_t h;
  if (nvs_open(kNvsNamespace, NVS_READWRITE, &h) != ESP_OK) return;
  int64_t start = esp_timer_get_time();
  bool ok = nvs_set_blob(h, kNvsTestKey, data.data(), data.size()) == ESP_OK && nvs_commit(h) == ESP_OK;
  int64_t written = esp_timer_get_time();
  nvs_erase_key(h, kNvsTestKey);
  nvs_commit(h);
  int64_t deleted = esp_timer_get_time();
  nvs_close(h);
  nvs_stats_t stats{};
  nvs_get_stats(nullptr, &stats);
  std::printf("[save] %u bytes: write %.1f ms%s, delete %.1f ms | NVS entries used %u of %u\n", (unsigned)data.size(),
              (written - start) / 1000.0, ok ? "" : " (failed)", (deleted - written) / 1000.0,
              (unsigned)stats.used_entries, (unsigned)stats.total_entries);
}

// `save cut`: the power-cut test (Documentation/Storage_and_speed_plan.md, step 5). Saves the game again and again,
// each save as soon as the last one is stored, so a reset at any moment lands in the middle of one. "[save] stored N"
// means save N is on the card and in the mirror: after a reset the save loaded must be N or the one after it.
// `save cut` again stops it.
bool g_save_cut = false;
std::atomic<bool> g_save_cut_ready{true}; // the last save of the test is stored (set on the storage task)

void save_cut_step() { // main loop, LVGL locked
  if (!g_save_cut || !g_save_cut_ready) return;
  g_save_cut_ready = false;
  app_save_now();
  uint32_t number = app_save_number();
  g_platform.run_storage_job([number] { // after the save's own job: the jobs run in turn
    std::printf("[save] stored %u\n", (unsigned)number);
    g_save_cut_ready = true;
  });
}

// Internal RAM through start-up, to find what takes it lowest: after each step, the free KB and the lowest it went
// during that step (the first: before app_main), printed as one line once the game has started.
//
// The lowest is watched a step at a time because ESP-IDF's lowest-since-start-up is misleading here: it adds up each
// region of internal RAM at its own lowest, and something before app_main fills one region for a moment, so it read
// 7 KB while start-up never went below 36 KB (Decisions_to_review.md, D58). Even a step's lowest is summed over the
// regions, so the true low point may be a little higher. The watch goes on after start-up for `mem`.
std::string g_ram_steps;

void ram_mark(const char* step) { // ends one step's watch and starts the next one's
  char text[64];
  std::snprintf(text, sizeof text, " %s %u/%u", step, (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
                (unsigned)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL) / 1024));
  g_ram_steps += text;
  heap_caps_monitor_local_minimum_free_size_start(); // again: a new watch (heap_caps.c in ESP-IDF 5.5)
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
  char text[192]; // `update get URL` and `voice key KEY` need the room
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

// `update`: which app slot runs, its version and state, and the last firmware that failed its trial.
void update_report() {
  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
  esp_ota_get_state_partition(running, &state);
  const char* states[] = {"new", "on trial", "kept", "failed", "aborted"};
  std::printf("[update] running %s at 0x%06x: version %s, %s; failed before: %s\n", running->label,
              (unsigned)running->address, g_platform.firmware_version().c_str(),
              state <= ESP_OTA_IMG_ABORTED ? states[state] : "no state (flashed over USB)",
              g_platform.firmware_failed_version().empty() ? "none" : g_platform.firmware_failed_version().c_str());
  std::printf("[update] %s\n", app_update_status().c_str());
}

// `update copy`: a test of the update machinery without a memory card. Copies the running firmware into the other
// app slot through the same steps an update uses (firmware_begin, _write, _finish on the storage task), then
// restarts into the copy, which has to pass its 10-second trial like any new firmware. The game is saved first.
void update_copy_test() {
  app_save_now();
  g_platform.run_storage_job([] {
    const esp_partition_t* running = esp_ota_get_running_partition();
    const size_t piece = 16 * 1024, bytes = running->size;
    std::vector<uint8_t> buffer(piece);
    int64_t start = esp_timer_get_time();
    if (!g_platform.firmware_begin(bytes)) return (void)std::printf("[update] copy: begin failed\n");
    for (size_t at = 0; at < bytes; at += piece) {
      if (esp_partition_read(running, at, buffer.data(), piece) != ESP_OK ||
          !g_platform.firmware_write(buffer.data(), piece)) {
        g_platform.firmware_abort();
        return (void)std::printf("[update] copy: writing failed at %u\n", (unsigned)at);
      }
      if (at % (1024 * 1024) == 0) std::printf("[update] copy: %u KB\n", (unsigned)(at / 1024));
    }
    if (!g_platform.firmware_finish()) return (void)std::printf("[update] copy: the copy didn't check out\n");
    std::printf("[update] copy: %u KB written in %.1f s, stack left %u bytes; restarting into it\n",
                (unsigned)(bytes / 1024), (esp_timer_get_time() - start) / 1e6,
                (unsigned)uxTaskGetStackHighWaterMark(nullptr));
    g_platform.restart();
  });
}

void print_help() {
  std::printf(
      "commands: time YYYY-MM-DD HH:MM[:SS] | shake | facedown | pickup | task | print | reset | restore | imu | "
      "calibrate | upright [DEG] | turn [on|off|DEG] | battery | batterylog [clear] | vol N | "
      "voice [server URL|key KEY|model NAME|test] | mem | perf | save [cut] "
      "| sd | "
      "update [get URL|install|server URL|check|copy] | "
      "freeze [screen] | show NAME | open NAME | room on|off | wake | "
      "swipe left|right|up|down\n");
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
  } else if (!std::strncmp(s, "turn ", 5) && (std::isdigit((unsigned char)s[5]) || s[5] == '-')) {
    board::display_turn_hold(std::strtof(s + 5, nullptr));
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
  } else if (!std::strcmp(s, "voice") || !std::strncmp(s, "voice ", 6)) {
    board::voice_command(s[5] ? s + 6 : "");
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
  } else if (!std::strcmp(s, "wake")) {
    app_debug_wake();
  } else if (!std::strncmp(s, "open ", 5)) {
    open_timed(s + 5);
  } else if (!std::strcmp(s, "room off") || !std::strcmp(s, "room on")) {
    app_debug_show_room(!std::strcmp(s, "room on"));
  } else if (!std::strncmp(s, "show ", 5)) {
    if (!app_debug_show(s + 5)) {
      std::printf("[show] no screen called '%s'. Screens:", s + 5);
      for (const std::string& name : app_debug_screens()) std::printf(" '%s'", name.c_str());
      std::printf("\n");
    }
  } else if (!std::strcmp(s, "save")) {
    save_speed_test();
  } else if (!std::strcmp(s, "save cut")) {
    g_save_cut = !g_save_cut;
  } else if (!std::strcmp(s, "freeze") || !std::strcmp(s, "freeze screen")) {
    board::watchdog_test(!std::strcmp(s, "freeze screen"));
  } else if (!std::strcmp(s, "sd")) {
    board::card_report();
  } else if (!std::strcmp(s, "assets")) {
    std::printf("%s\n", app_debug_assets().c_str());
  } else if (!std::strcmp(s, "update")) {
    update_report();
  } else if (!std::strcmp(s, "update copy")) {
    update_copy_test();
  } else if (!std::strncmp(s, "update get ", 11)) {
    app_update_download(s + 11);
  } else if (!std::strncmp(s, "update server ", 14)) {
    app_update_set_server(std::strcmp(s + 14, "none") ? s + 14 : "");
    update_report();
  } else if (!std::strcmp(s, "update check")) {
    app_update_check();
  } else if (!std::strcmp(s, "update install")) {
    if (!app_update_install()) std::printf("[update] no update is offered\n");
  } else if (!std::strcmp(s, "mem")) {
    // The display needs DMA-capable internal RAM: its two strip buffers and the turned picture's two bands. A swipe
    // needs two 434 KB blocks of PSRAM for its snapshots. "Lowest" is since the last `mem` (or start-up): see ram_mark.
    std::printf("[mem] internal free %u (lowest %u, largest block %u), psram free %u (lowest %u, largest block %u)\n",
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    heap_caps_monitor_local_minimum_free_size_start();
    // What holds PSRAM: LVGL (widgets, styles, the image cache and a swipe's snapshots, 434 KB each) and the art.
    std::printf("[mem] psram heap %u KB | lvgl %u KB (most %u KB since the last mem) | %s\n",
                (unsigned)(heap_caps_get_total_size(MALLOC_CAP_SPIRAM) / 1024), (unsigned)(lvgl_memory_bytes() / 1024),
                (unsigned)(lvgl_memory_peak() / 1024), app_debug_assets().c_str());
  } else {
    print_help();
  }
}

void handle_commands() {
  if (!g_command_queue) return;
  Command cmd;
  while (xQueueReceive(g_command_queue, &cmd, 0) == pdTRUE) {
    bool secret = !std::strncmp(cmd.text, "voice key ", 10);
    std::printf("> %s\n", secret ? "voice key ..." : cmd.text);
    run_command(cmd.text);
  }
}

// When the internet time arrives, set the RTC from it (on the main task, like the `time` command).
void handle_time() {
  pet::Time t;
  if (board::wifi_take_time(t)) board::clock_set(t);
}

// LVGL draws each frame in strips. The board package puts the two strip buffers in PSRAM, which is slow to draw
// into, and the panel's DMA can't read PSRAM, so every strip was also copied into a temporary internal buffer
// before it was sent. Strips in internal DMA-capable RAM are drawn faster and sent as they are (a swipe's flush went
// from 24 to 14 ms a frame). 24 rows each, 22 KB: 40 rows were no faster and left too little internal RAM for Wi-Fi.
// Called before Wi-Fi starts, while internal RAM is still free; if there isn't room, the PSRAM strips stay. The board
// package's PSRAM strips (2 x 46 KB) stay allocated, unused: it has no call to free them.
void use_internal_draw_buffers(lv_display_t* display) {
  const size_t bytes = (size_t)kDrawBufferRows * lv_display_get_horizontal_resolution(display) * sizeof(uint16_t);
  constexpr uint32_t kCaps = MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT;
  void* first = heap_caps_aligned_alloc(LV_DRAW_BUF_ALIGN, bytes, kCaps);
  void* second = heap_caps_aligned_alloc(LV_DRAW_BUF_ALIGN, bytes, kCaps);
  if (!first || !second) {
    ESP_LOGW(TAG, "no internal RAM for the draw buffers: drawing stays in PSRAM");
    heap_caps_free(first);
    heap_caps_free(second);
    return;
  }
  lv_display_set_buffers(display, first, second, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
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

// After an update the bootloader starts the new firmware "on trial": if it restarts before marking itself good, the
// bootloader goes back to the firmware before it. Good means it has started (the card tried, the save loaded, the
// screen built) and run for kTrialSeconds without crashing, with the screen still being drawn.
constexpr int kTrialSeconds = 10;

void mark_firmware_good() {
#ifdef PET_LOOK_ONLY
  return; // the look-only build stays on trial: the next restart goes back to the firmware before it
#endif
  static bool done = false;
  if (done || esp_timer_get_time() < kTrialSeconds * 1000000LL || !board::watchdog_screen_alive()) return;
  done = true;
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
      state == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    std::printf("[update] the new firmware passed its trial: it is kept\n");
  }
}

extern "C" void app_main(void) {
  ram_mark("before");
  board::watchdog_start(); // restarts the board if start-up or the main loop hangs
  // The game's days are many small blocks: in PSRAM, not the internal RAM small blocks would go to (state.hpp).
  pet::day_memory = [](size_t bytes) { return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM); };
  init_nvs();
  console_start();
  board::clock_init();
  board::power_init();
  board::battery_log_init();
  ram_mark("nvs+clock+power");

  if (!bsp_display_start()) {
    // Restart rather than stay dark: it may work the second time, and a new firmware on trial is rolled back.
    ESP_LOGE(TAG, "display start failed: restarting");
    vTaskDelay(pdMS_TO_TICKS(5000));
    esp_restart();
  }
  ram_mark("display");
  bsp_display_lock(-1);
  use_internal_draw_buffers(lv_display_get_default());
  bsp_display_unlock();
  ram_mark("draw-buffers");
  board::audio_init();
  ram_mark("audio");
  board::voice_init();
  board::wifi_start(); // after the display, so the panel gets its internal RAM first
  ram_mark("wifi");
  board::card_mount(); // before the game starts, and outside the display lock: mounting takes a moment
  ram_mark("card");

  bsp_display_lock(-1);
  board::display_turn_start(lv_display_get_default());
  ram_mark("turn");
  app_init(g_platform);
  board::watchdog_watch_screen();
  bsp_display_unlock();
  board::watchdog_report_restart(g_platform);
  ram_mark("game");

  g_motion_queue = xQueueCreate(8, sizeof(MotionEvent));
  board::imu_start(on_motion);
  ram_mark("imu");
  std::printf("[mem] internal KB free/lowest during each start-up step:%s\n", g_ram_steps.c_str());
  print_help();

  for (;;) {
    board::watchdog_feed();
    mark_firmware_good();
    bsp_display_lock(-1);
    app_update(); // not app_loop(): the board package's LVGL task already runs LVGL (and draws)
    handle_motion();
    board::display_turn_update();
    handle_commands();
    save_cut_step();
    handle_time();
    board::battery_log_update();
    perf_report();
    bsp_display_unlock();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
