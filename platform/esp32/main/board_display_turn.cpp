// Turns the picture on the panel so it stays upright whichever way the board is held.
//
// LVGL draws the screen upright in strips, as before. The board package's display adapter lets us replace the
// call that sends each strip to the panel (custom_draw_bitmap), and that is the whole hook:
//   - Every strip is copied into a full-screen picture (PSRAM), so the upright screen is always at hand.
//   - Not turned: the strip goes on to the panel unchanged, exactly as before.
//   - Turned: nothing is sent until the frame's last strip. Then the part of the panel the frame changed (the
//     box round the changed area, turned) is drawn from the picture, a band at a time, and sent. When the angle
//     itself changed, that is the whole screen, trimmed to the circle.
//
// The handshake with LVGL: each send to the panel ends with an interrupt that tells LVGL the strip is done.
// Returning ESP_ERR_NOT_ALLOWED tells the adapter nothing was sent, and it tells LVGL itself. The bands are drawn
// from the picture, never from LVGL's strips, so LVGL hearing "done" early never lets it overwrite something
// still being sent.
//
// The bands: two in internal RAM, used in turn. The panel driver sends internal RAM as it is (from PSRAM it would
// first copy the band into a block of internal RAM it borrows for each send), and the send returns while the band
// is still going out, so the next band is drawn meanwhile. Each send starts by waiting for the one before it to
// finish, so the band being drawn is never one still being sent.
//
// Everything here runs with the display locked: the draw and touch hooks in LVGL's task, the update in the
// main loop.
#include "board_display_turn.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "board_imu.hpp"
#include "bsp/esp-bsp.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_lv_adapter_display.h"
#include "esp_timer.h"
#include "hal/screen_turn.hpp"

namespace board {
namespace {

const char* const TAG = "turn";
constexpr int kSize = hal::kTurnScreen;
// 16 full rows (15 KB): two of these, with LVGL's strips, leave enough internal RAM for Wi-Fi and the rest.
// Narrower bands near the top and bottom of the circle take more rows. Smaller bands cost a few commands each.
constexpr int kBandPixels = kSize * 16;

uint16_t* s_picture = nullptr;             // the screen as LVGL drew it, upright, in the panel's byte order
uint16_t* s_bands[2] = {nullptr, nullptr}; // bands of the turned picture on their way to the panel
int s_next_band = 0;                       // the one to draw next: not the one sent last
lv_indev_read_cb_t s_touch_read = nullptr;

hal::TurnFollower s_turn;
bool s_on = true;
bool s_held = false; // display_turn_hold(): stay at s_held_deg
float s_held_deg = 0;
bool s_paused = false;
int64_t s_last_us = 0;

float s_angle = 0;       // the angle the next frame is shown at
float s_shown = 0;       // the angle the panel shows now
hal::TurnArea s_changed; // what LVGL has redrawn in this frame so far (upright picture coordinates)

void add_changed(int x1, int y1, int x2, int y2) {
  if (s_changed.empty()) {
    s_changed = {x1, y1, x2, y2};
    return;
  }
  s_changed.x1 = std::min(s_changed.x1, x1);
  s_changed.y1 = std::min(s_changed.y1, y1);
  s_changed.x2 = std::max(s_changed.x2, x2);
  s_changed.y2 = std::max(s_changed.y2, y2);
}

// Draws the panel area of the picture turned by angle and sends it, band by band, skipping the corners
// outside the circle. ESP_ERR_NOT_ALLOWED when there was nothing to send.
esp_err_t send_turned(esp_lcd_panel_handle_t panel, const hal::TurnArea& area, float angle) {
  int width = area.x2 - area.x1 + 1;
  int rows = std::max(2, (kBandPixels / width) & ~1); // even, as the panel wants
  bool sent = false;
  for (int y1 = area.y1; y1 <= area.y2; y1 += rows) {
    int y2 = std::min(area.y2, y1 + rows - 1);
    int x1, x2;
    hal::turn_circle_span(y1, y2, x1, x2);
    x1 = std::max(x1, area.x1);
    x2 = std::min(x2, area.x2);
    if (x2 < x1) continue;
    uint16_t* band = s_bands[s_next_band];
    s_next_band ^= 1;
    hal::turn_band(s_picture, angle, x1, y1, x2, y2, band);
    esp_err_t err = esp_lcd_panel_draw_bitmap(panel, x1, y1, x2 + 1, y2 + 1, band);
    if (err != ESP_OK) return err; // the adapter then tells LVGL itself, so it never waits for ever
    sent = true;
  }
  return sent ? ESP_OK : ESP_ERR_NOT_ALLOWED;
}

// Takes the place of esp_lcd_panel_draw_bitmap for each strip LVGL draws. The end coordinates are exclusive.
esp_err_t draw_strip(lv_display_t* display, esp_lcd_panel_handle_t panel, int x1, int y1, int x_end, int y_end,
                     const void* pixels, void*) {
  int width = x_end - x1;
  const uint16_t* from = (const uint16_t*)pixels;
  for (int y = y1; y < y_end; y++) std::memcpy(&s_picture[y * kSize + x1], from + (y - y1) * width, width * 2);
  add_changed(x1, y1, x_end - 1, y_end - 1);
  bool last = lv_display_flush_is_last(display);

  if (s_angle == 0 && s_shown == 0) {
    if (last) s_changed = {};
    return esp_lcd_panel_draw_bitmap(panel, x1, y1, x_end, y_end, pixels);
  }
  if (!last) return ESP_ERR_NOT_ALLOWED; // wait for the rest of the frame
  hal::TurnArea area =
      s_angle != s_shown ? hal::TurnArea{0, 0, kSize - 1, kSize - 1} : hal::turned_bounds(s_changed, s_angle);
  s_changed = {};
  s_shown = s_angle;
  return send_turned(panel, area, s_angle);
}

// Touches are on the turned panel; LVGL needs to know where they are on the upright screen.
void read_touch(lv_indev_t* touch, lv_indev_data_t* data) {
  s_touch_read(touch, data);
  int x = (int)data->point.x, y = (int)data->point.y;
  hal::turn_touch(s_shown, x, y);
  data->point.x = x;
  data->point.y = y;
}

} // namespace

void display_turn_start(lv_display_t* display) {
  const size_t band_bytes = (size_t)kBandPixels * sizeof(uint16_t);
  s_picture = (uint16_t*)heap_caps_calloc((size_t)kSize * kSize, sizeof(uint16_t), MALLOC_CAP_SPIRAM);
  for (uint16_t*& band : s_bands)
    band = (uint16_t*)heap_caps_malloc(band_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  if (!s_bands[0] || !s_bands[1]) {
    // Slower but it works: the driver copies a PSRAM band before the send returns, so one band can be reused.
    ESP_LOGW(TAG, "no internal RAM for the bands: turning from PSRAM, slower");
    heap_caps_free(s_bands[0]);
    heap_caps_free(s_bands[1]);
    s_bands[0] = s_bands[1] = (uint16_t*)heap_caps_malloc(band_bytes, MALLOC_CAP_SPIRAM);
  }
  lv_indev_t* touch = bsp_display_get_input_dev();
  if (!s_picture || !s_bands[0] || !touch) {
    ESP_LOGE(TAG, "no room for the turning picture: the screen stays upright");
    heap_caps_free(s_picture);
    heap_caps_free(s_bands[0]);
    if (s_bands[1] != s_bands[0]) heap_caps_free(s_bands[1]);
    s_picture = s_bands[0] = s_bands[1] = nullptr;
    return;
  }
  static const esp_lv_adapter_draw_bitmap_callbacks_t kCallbacks = {.custom_draw_bitmap = draw_strip};
  if (esp_lv_adapter_set_draw_bitmap_callbacks(display, &kCallbacks, nullptr) != ESP_OK) {
    ESP_LOGE(TAG, "can't hook into the display: the screen stays upright");
    return; // s_picture stays, unused: display_turn_update() checks s_touch_read
  }
  s_touch_read = lv_indev_get_read_cb(touch);
  lv_indev_set_read_cb(touch, read_touch);
  lv_obj_invalidate(lv_screen_active()); // draw everything once, so the picture is complete
}

void display_turn_update() {
  int64_t now_us = esp_timer_get_time();
  float elapsed_ms = s_last_us ? (float)(now_us - s_last_us) / 1000.0f : 0;
  s_last_us = now_us;
  if (!s_touch_read) return;

  ScreenGravity gravity = imu_screen_gravity();
  s_turn.step_deg = hal::kTurnCaseStepDeg;
  if (s_held)
    s_turn.target = s_held_deg;
  else if (s_on)
    s_turn.tilt(gravity.x, gravity.y);
  else
    s_turn.target = 0;
  if (s_paused || !s_turn.advance(elapsed_ms)) return;
  s_angle = s_turn.angle;
  // Nothing on the screen may have changed, and LVGL only sends what changed. Mark one corner as changed:
  // that costs nothing to draw, and draw_strip() then sends the whole picture at the new angle.
  lv_area_t corner = {0, 0, 1, 1};
  lv_obj_invalidate_area(lv_screen_active(), &corner);
}

void display_turn_set_on(bool on) {
  s_on = on;
  s_held = false;
}

void display_turn_hold(float degrees) {
  s_held = true;
  s_held_deg = hal::turn_wrap(degrees);
}

bool display_turn_on() {
  return s_on;
}

float display_turn_angle() {
  return s_shown;
}

void display_turn_set_paused(bool paused) {
  s_paused = paused;
}

} // namespace board
