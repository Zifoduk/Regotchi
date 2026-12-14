#include "board_clock.hpp"

#include <cstdio>
#include <cstring>

#include "bsp/esp-bsp.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"

namespace board {
namespace {

const char* const TAG = "clock";
constexpr uint8_t kRtcAddr = 0x51;     // PCF85063
constexpr uint8_t kRegSeconds = 0x04;  // seconds, minutes, hours, days, weekdays, months, years
constexpr int kI2cTimeoutMs = 100;

i2c_master_dev_handle_t s_rtc = nullptr;
pet::Time s_base = 0;      // local time at s_base_us
int64_t s_base_us = 0;

int from_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
uint8_t to_bcd(int v) { return (uint8_t)(((v / 10) << 4) | (v % 10)); }

bool rtc_read(pet::Time& out) {
  if (!s_rtc) return false;
  uint8_t reg = kRegSeconds, r[7];
  if (i2c_master_transmit_receive(s_rtc, &reg, 1, r, sizeof r, kI2cTimeoutMs) != ESP_OK) {
    ESP_LOGW(TAG, "RTC not answering");
    return false;
  }
  if (r[0] & 0x80) {  // OS flag: the oscillator stopped, so the time is not valid
    ESP_LOGW(TAG, "RTC lost power");
    return false;
  }
  int sec = from_bcd(r[0] & 0x7F), min = from_bcd(r[1] & 0x7F), hour = from_bcd(r[2] & 0x3F);
  int day = from_bcd(r[3] & 0x3F), month = from_bcd(r[5] & 0x1F), year = 2000 + from_bcd(r[6]);
  if (year < 2025 || month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || min > 59 || sec > 59) {
    ESP_LOGW(TAG, "RTC holds an invalid time");
    return false;
  }
  out = pet::make_time(year, month, day, hour, min) + sec;
  return true;
}

bool rtc_write(pet::Time t) {
  if (!s_rtc) return false;
  int year, month, day;
  pet::date_of(t, year, month, day);
  int m = pet::minute_of_day(t);
  int sec = (int)(((t % 60) + 60) % 60);
  int weekday = (int)((((t / pet::kDay) + 4) % 7 + 7) % 7);  // 0 = Sunday; 1970-01-01 was a Thursday
  // Writing the seconds register also clears the OS (oscillator stopped) flag.
  uint8_t buf[8] = {kRegSeconds,  to_bcd(sec),   to_bcd(m % 60),     to_bcd(m / 60),
                    to_bcd(day), (uint8_t)weekday, to_bcd(month), to_bcd(year - 2000)};
  return i2c_master_transmit(s_rtc, buf, sizeof buf, kI2cTimeoutMs) == ESP_OK;
}

// __DATE__ and __TIME__ are the build machine's local time: a fair guess until `time` is sent.
pet::Time build_time() {
  static const char kMonths[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {};
  int day = 1, year = 2026, h = 0, mi = 0, s = 0;
  std::sscanf(__DATE__, "%3s %d %d", mon, &day, &year);
  std::sscanf(__TIME__, "%d:%d:%d", &h, &mi, &s);
  const char* p = std::strstr(kMonths, mon);
  int month = p ? (int)(p - kMonths) / 3 + 1 : 1;
  return pet::make_time(year, month, day, h, mi) + s;
}

void log_time(const char* what, pet::Time t) {
  int y, mo, d;
  pet::date_of(t, y, mo, d);
  int m = pet::minute_of_day(t);
  ESP_LOGI(TAG, "%s %04d-%02d-%02d %02d:%02d", what, y, mo, d, m / 60, m % 60);
}

}  // namespace

void clock_init() {
  ESP_ERROR_CHECK(bsp_i2c_init());
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = kRtcAddr;
  cfg.scl_speed_hz = 400000;
  if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &cfg, &s_rtc) != ESP_OK) s_rtc = nullptr;

  pet::Time t;
  if (rtc_read(t)) {
    log_time("RTC says", t);
  } else {
    t = build_time();
    rtc_write(t);
    log_time("Clock not set, using the build time", t);
  }
  s_base = t;
  s_base_us = esp_timer_get_time();
}

pet::Time clock_now() { return s_base + (esp_timer_get_time() - s_base_us) / 1000000; }

bool clock_set(pet::Time t) {
  bool ok = rtc_write(t);
  s_base = t;
  s_base_us = esp_timer_get_time();
  log_time(ok ? "Clock set to" : "RTC write failed; running clock set to", t);
  return ok;
}

}  // namespace board
