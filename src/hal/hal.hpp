// Hardware abstraction: everything the app needs from a device.
// platform/sim implements it with SDL2; platform/esp32 (later) with the
// Waveshare board's drivers. The display and touch are registered with LVGL
// directly by the platform, so they don't appear here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

#include "game/time_util.hpp"

namespace hal {

enum class Motion {
  Shake,     // IMU: device shaken -> play with the cat
  DeskTap,   // IMU: sharp tap on the desk -> log a glass of water
  FaceDown,  // IMU: laid face down -> start a focus expedition
  PickUp,    // IMU: lifted / turned face up -> wake, abort focus
};

enum class Calibration {
  Ok,
  NotStill,  // the device moved during the measurement
  NoSensor,
};

class Platform {
 public:
  virtual ~Platform() = default;

  // Local wall-clock time in seconds (timezone already applied). From the RTC on the device.
  virtual pet::Time local_time() = 0;

  // Screen brightness 0..255. AMOLED: lower also saves power.
  virtual void set_brightness(uint8_t level) = 0;

  // Queue a tone; frequency 0 is a rest. Tones play one after another.
  virtual void tone(int freq_hz, int ms, int volume) = 0;

  // Play a sound clip (mono, signed 16-bit, hal::kAudioRate) over any tones, replacing
  // the clip that is playing. loop repeats it until stop_clip(). The samples must
  // stay valid while it plays (the generated clips are static).
  virtual void play_clip(const int16_t* samples, size_t count, bool loop, int volume) = 0;
  virtual void stop_clip() = 0;

  // Speech to text for adding tasks by voice (placeholder backend for now).
  // speech_begin() starts recording; speech_end() stops and returns the transcript.
  // On the device this will become asynchronous (recording goes to a Whisper server).
  virtual void speech_begin() {}
  virtual bool speech_end(std::string& text) { (void)text; return false; }

  // Motion sensor calibration. Call with the device lying flat, screen up, and still for the
  // last second: it records which way the screen faces, so FaceDown and PickUp work however
  // the sensor is mounted. The result is kept across restarts.
  virtual Calibration calibrate_motion() { return Calibration::NoSensor; }

  // Persistent storage (NVS / flash on the device, a file in the simulator).
  virtual bool load(std::string& out) = 0;
  virtual bool save(const std::string& data) = 0;
};

}  // namespace hal
