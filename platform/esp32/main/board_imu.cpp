#include "board_imu.hpp"

#include <cmath>
#include <cstdio>

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "qmi8658.h"

namespace board {
namespace {

const char* const TAG = "imu";

// ---- Tuning. All accelerations in g. Check them with the `imu` console command.
// Face down and pick up compare the direction of gravity with the "face down" direction
// that calibration recorded (Settings > Calibrate motion, or the `calibrate` command).
constexpr float kFaceDownDeg = 35;        // within this angle of face down counts as face down
constexpr float kPickUpDeg = 60;          // further than this from face down counts as picked up
constexpr int kFaceDownMs = 1500;         // held face down this long starts a focus expedition
constexpr int kPickUpMs = 300;
constexpr float kShakePeak = 0.90f;       // |total - 1 g| above this is a shake peak
constexpr int kShakePeaks = 4;            // this many peaks...
constexpr int kShakeWindowMs = 1200;      // ...within this time is a shake
constexpr int kShakeCooldownMs = 1500;
constexpr float kStillJerk = 0.035f;      // sample-to-sample change below this is "still"
constexpr int kStillBeforeTapMs = 400;    // a tap must come out of stillness...
constexpr float kTapJerk = 0.15f;         // ...as a jolt at least this big...
constexpr float kTapMaxJerk = 0.80f;      // ...but smaller than this (bigger is a knock or a lift)
constexpr int kTapSettleMs = 250;         // and be still again within this time
constexpr int kTapCooldownMs = 600;
constexpr float kCalibrateMaxDev = 0.08f; // calibration needs |a| within this of 1 g

constexpr int kPeriodMs = 10;             // 100 Hz polling
constexpr int kWindow = 1000 / kPeriodMs; // calibration averages the last second

const char* const kNvsNamespace = "imu";
const char* const kNvsKey = "down";

const float kFaceDownCos = std::cos(kFaceDownDeg * (float)M_PI / 180);
const float kPickUpCos = std::cos(kPickUpDeg * (float)M_PI / 180);

MotionCallback s_cb = nullptr;
volatile bool s_debug = false;
bool s_present = false;

// Shared between the IMU task and calibrate(): guarded by s_mux.
portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
float s_down[3] = {0, 0, -1};  // unit gravity vector when face down; default assumes Z is +1 g screen up
bool s_reset_face = false;    // calibration changed: forget the face-down state without an event
float s_win[kWindow][3];      // last second of readings
int s_win_pos = 0, s_win_count = 0;
int s_still_ms = 0;

void emit(hal::Motion m) {
  static const char* const kNames[] = {"shake", "desk tap", "face down", "pick up"};
  ESP_LOGI(TAG, "%s", kNames[(int)m]);
  if (s_cb) s_cb(m);
}

void load_calibration() {
  nvs_handle_t h;
  if (nvs_open(kNvsNamespace, NVS_READONLY, &h) != ESP_OK) {
    ESP_LOGW(TAG, "not calibrated: using the default orientation (Settings > Calibrate motion)");
    return;
  }
  float v[3];
  size_t len = sizeof v;
  if (nvs_get_blob(h, kNvsKey, v, &len) == ESP_OK && len == sizeof v) {
    s_down[0] = v[0]; s_down[1] = v[1]; s_down[2] = v[2];
    ESP_LOGI(TAG, "calibrated face down = (%+.2f, %+.2f, %+.2f)", v[0], v[1], v[2]);
  }
  nvs_close(h);
}

void save_calibration(const float v[3]) {
  nvs_handle_t h;
  if (nvs_open(kNvsNamespace, NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_blob(h, kNvsKey, v, 3 * sizeof(float));
  nvs_commit(h);
  nvs_close(h);
}

void imu_task(void* arg) {
  qmi8658_dev_t* dev = (qmi8658_dev_t*)arg;
  float px = 0, py = 0, pz = 0;
  float lx = 0, ly = 0, lz = 0;  // low-passed gravity
  bool have_prev = false, face_down = false;
  int down_ms = 0, up_ms = 0, now_ms = 0;
  int shake_peaks = 0, shake_start = -100000, last_peak = -100000, shake_until = 0;
  int tap_at = -1, tap_until = 0;
  bool tap_spoiled = false;
  int debug_ms = 0;
  float max_jerk_dbg = 0;

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(kPeriodMs));
    now_ms += kPeriodMs;
    float x, y, z;
    if (qmi8658_read_accel(dev, &x, &y, &z) != ESP_OK) continue;
    x /= 1000.0f; y /= 1000.0f; z /= 1000.0f;  // mg -> g

    float jerk = have_prev ? std::sqrt((x - px) * (x - px) + (y - py) * (y - py) + (z - pz) * (z - pz)) : 0;
    if (!have_prev) { lx = x; ly = y; lz = z; }
    px = x; py = y; pz = z;
    have_prev = true;
    float dev_g = std::fabs(std::sqrt(x * x + y * y + z * z) - 1.0f);
    lx += 0.1f * (x - lx); ly += 0.1f * (y - ly); lz += 0.1f * (z - lz);
    if (jerk > max_jerk_dbg) max_jerk_dbg = jerk;
    int prev_still_ms = s_still_ms;  // only this task writes it
    int still_ms = (jerk < kStillJerk) ? prev_still_ms + kPeriodMs : 0;

    // How closely gravity lines up with the calibrated face-down direction (1 = exactly).
    float down_cos;
    taskENTER_CRITICAL(&s_mux);
    s_win[s_win_pos][0] = x; s_win[s_win_pos][1] = y; s_win[s_win_pos][2] = z;
    s_win_pos = (s_win_pos + 1) % kWindow;
    if (s_win_count < kWindow) s_win_count++;
    s_still_ms = still_ms;
    float glen = std::sqrt(lx * lx + ly * ly + lz * lz);
    down_cos = glen > 0.5f ? (lx * s_down[0] + ly * s_down[1] + lz * s_down[2]) / glen : 0;
    bool reset_face = s_reset_face;
    s_reset_face = false;
    taskEXIT_CRITICAL(&s_mux);
    if (reset_face) { face_down = false; down_ms = up_ms = 0; }

    // Face down / picked up.
    if (!face_down) {
      down_ms = (down_cos > kFaceDownCos && dev_g < 0.3f) ? down_ms + kPeriodMs : 0;
      if (down_ms >= kFaceDownMs) { face_down = true; up_ms = 0; emit(hal::Motion::FaceDown); }
    } else {
      up_ms = (down_cos < kPickUpCos) ? up_ms + kPeriodMs : 0;
      if (up_ms >= kPickUpMs) { face_down = false; down_ms = 0; emit(hal::Motion::PickUp); }
    }

    // Shake: several strong peaks in a short time.
    if (dev_g > kShakePeak && now_ms - last_peak > 80) {
      if (now_ms - shake_start > kShakeWindowMs) { shake_start = now_ms; shake_peaks = 0; }
      shake_peaks++;
      last_peak = now_ms;
      if (shake_peaks >= kShakePeaks && now_ms >= shake_until) {
        shake_peaks = 0;
        shake_until = now_ms + kShakeCooldownMs;
        tap_at = -1;
        emit(hal::Motion::Shake);
      }
    }

    // Desk tap: one small jolt out of stillness that dies away quickly.
    if (tap_at < 0) {
      if (!face_down && prev_still_ms >= kStillBeforeTapMs && jerk >= kTapJerk && jerk < kTapMaxJerk &&
          now_ms >= tap_until && now_ms >= shake_until) {
        tap_at = now_ms;
        tap_spoiled = false;
      }
    } else {
      if (jerk >= kTapMaxJerk) tap_spoiled = true;
      if (now_ms - tap_at >= kTapSettleMs) {
        if (!tap_spoiled && jerk < kStillJerk) {
          tap_until = now_ms + kTapCooldownMs;
          emit(hal::Motion::DeskTap);
        }
        tap_at = -1;
      }
    }

    if (s_debug && (debug_ms += kPeriodMs) >= 200) {
      debug_ms = 0;
      float deg = std::acos(std::fmax(-1.0f, std::fmin(1.0f, down_cos))) * 180 / (float)M_PI;
      std::printf("[imu] x=%+.2f y=%+.2f z=%+.2f  from face down=%3.0f deg%s  |a|-1=%.2f  max jerk=%.3f  still=%dms\n",
                  x, y, z, deg, face_down ? " (face down)" : "", dev_g, max_jerk_dbg, still_ms);
      max_jerk_dbg = 0;
    }
  }
}

}  // namespace

void imu_start(MotionCallback cb) {
  s_cb = cb;
  static qmi8658_dev_t dev;
  if (qmi8658_init(&dev, bsp_i2c_get_handle(), QMI8658_ADDRESS_HIGH) != ESP_OK) {
    ESP_LOGE(TAG, "QMI8658 not found; motion gestures are off");
    return;
  }
  qmi8658_set_accel_range(&dev, QMI8658_ACCEL_RANGE_4G);
  qmi8658_set_accel_odr(&dev, QMI8658_ACCEL_ODR_250HZ);
  qmi8658_set_accel_unit_mg(&dev, true);
  qmi8658_enable_sensors(&dev, QMI8658_ENABLE_ACCEL);
  load_calibration();
  s_present = true;
  xTaskCreate(imu_task, "imu", 4096, &dev, 4, nullptr);
}

hal::Calibration imu_calibrate() {
  if (!s_present) return hal::Calibration::NoSensor;
  float sum[3] = {0, 0, 0};
  int count, still_ms;
  taskENTER_CRITICAL(&s_mux);
  count = s_win_count;
  still_ms = s_still_ms;
  for (int i = 0; i < count; i++)
    for (int k = 0; k < 3; k++) sum[k] += s_win[i][k];
  taskEXIT_CRITICAL(&s_mux);

  if (count < kWindow || still_ms < 1000) {
    ESP_LOGW(TAG, "calibration failed: the device moved (still for %d ms)", still_ms);
    return hal::Calibration::NotStill;
  }
  float g[3] = {sum[0] / count, sum[1] / count, sum[2] / count};
  float len = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
  if (std::fabs(len - 1.0f) > kCalibrateMaxDev) {
    ESP_LOGW(TAG, "calibration failed: |a| = %.2f g", len);
    return hal::Calibration::NotStill;
  }
  // Lying screen up, gravity points out of the back; face down it points out of the screen.
  float down[3] = {-g[0] / len, -g[1] / len, -g[2] / len};
  taskENTER_CRITICAL(&s_mux);
  s_down[0] = down[0]; s_down[1] = down[1]; s_down[2] = down[2];
  s_reset_face = true;
  taskEXIT_CRITICAL(&s_mux);
  save_calibration(down);
  ESP_LOGI(TAG, "calibrated: face down = (%+.2f, %+.2f, %+.2f)", down[0], down[1], down[2]);
  return hal::Calibration::Ok;
}

void imu_set_debug(bool on) { s_debug = on; }
bool imu_debug() { return s_debug; }

}  // namespace board
