// Hardware abstraction: everything the app needs from a device.
// platform/sim implements it with SDL2; platform/esp32 (later) with the
// Waveshare board's drivers. The display and touch are registered with LVGL
// directly by the platform, so they don't appear here.
#pragma once
#include <cstdint>
#include <string>

#include "core/time_util.hpp"

namespace hal {

enum class Motion {
  Shake,     // IMU: device shaken -> play with the cat
  DeskTap,   // IMU: sharp tap on the desk -> log a glass of water
  FaceDown,  // IMU: laid face down -> start a focus expedition
  PickUp,    // IMU: lifted / turned face up -> wake, abort focus
};

class Platform {
 public:
  virtual ~Platform() = default;

  // Local wall-clock time in seconds (timezone already applied). From the RTC on the device.
  virtual pet::Time local_time() = 0;

  // Screen brightness 0..255. AMOLED: lower also saves power.
  virtual void set_brightness(uint8_t level) = 0;

  // Queue a tone; frequency 0 is a rest. Tones play one after another.
  virtual void tone(int freq_hz, int ms) = 0;

  // Persistent storage (NVS / flash on the device, a file in the simulator).
  virtual bool load(std::string& out) = 0;
  virtual bool save(const std::string& data) = 0;
};

}  // namespace hal
