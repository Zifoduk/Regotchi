#include "board_power.hpp"

#include <algorithm>

#include "bsp/esp-bsp.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"

namespace board {
namespace {

const char* const TAG = "power";
constexpr uint8_t kPmuAddr = 0x34;          // AXP2101
constexpr uint8_t kRegStatus = 0x00;        // bit 5: USB power good, bit 3: battery present
constexpr uint8_t kRegGaugeControl = 0x18;  // bit 3: fuel gauge on
constexpr uint8_t kRegBatteryDetect = 0x68; // bit 0: battery detection on
constexpr uint8_t kRegPercent = 0xA4;       // the fuel gauge's battery percentage
constexpr uint8_t kUsbGood = 1 << 5;
constexpr uint8_t kBatteryPresent = 1 << 3;
constexpr int kI2cTimeoutMs = 100;
constexpr int64_t kReadEveryUs = 5 * 1000000; // the charge changes slowly; keep the shared bus free

i2c_master_dev_handle_t s_pmu = nullptr;
hal::Battery s_battery;   // the last reading
int64_t s_read_at_us = 0; // when it was taken (0 = never)

bool read_register(uint8_t reg, uint8_t& value) {
  return i2c_master_transmit_receive(s_pmu, &reg, 1, &value, 1, kI2cTimeoutMs) == ESP_OK;
}

bool write_register(uint8_t reg, uint8_t value) {
  uint8_t buf[2] = {reg, value};
  return i2c_master_transmit(s_pmu, buf, sizeof buf, kI2cTimeoutMs) == ESP_OK;
}

// Sets one bit, leaving the rest of the register as the chip has it.
bool set_bit(uint8_t reg, uint8_t bit) {
  uint8_t value;
  if (!read_register(reg, value)) return false;
  return (value & bit) || write_register(reg, value | bit);
}

} // namespace

void power_init() {
  ESP_ERROR_CHECK(bsp_i2c_init());
  i2c_device_config_t cfg = {};
  cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  cfg.device_address = kPmuAddr;
  cfg.scl_speed_hz = 400000;
  if (i2c_master_bus_add_device(bsp_i2c_get_handle(), &cfg, &s_pmu) != ESP_OK) s_pmu = nullptr;

  if (!s_pmu || !set_bit(kRegBatteryDetect, 1 << 0) || !set_bit(kRegGaugeControl, 1 << 3)) {
    ESP_LOGW(TAG, "no power chip found: the battery won't be shown");
    s_pmu = nullptr;
  }
}

hal::Battery power_battery() {
  if (!s_pmu) return {};
  int64_t now_us = esp_timer_get_time();
  if (s_read_at_us != 0 && now_us - s_read_at_us < kReadEveryUs) return s_battery;
  s_read_at_us = now_us;

  uint8_t status, percent;
  if (!read_register(kRegStatus, status) || !read_register(kRegPercent, percent)) return s_battery; // keep the last
  s_battery.present = status & kBatteryPresent;
  s_battery.plugged_in = status & kUsbGood;
  s_battery.percent = std::min((int)percent, 100);
  return s_battery;
}

} // namespace board
