// Hardware abstraction: everything the app needs from a device.
// platform/sim implements it with SDL2; platform/esp32 (later) with the
// Waveshare board's drivers. The display and touch are registered with LVGL
// directly by the platform, so they don't appear here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "game/time_util.hpp"

namespace hal {

enum class Motion {
  Shake,    // IMU: device shaken -> play with the cat
  FaceDown, // IMU: laid face down -> start a focus expedition
  PickUp,   // IMU: lifted / turned face up -> wake, abort focus
};

enum class Calibration {
  Ok,
  NotStill, // the device moved during the measurement
  NoSensor,
};

// A Wi-Fi network found by a scan.
struct WifiNetwork {
  std::string ssid;     // the network's name
  int bars = 0;         // signal strength, 1 (weak) to 4 (strong)
  bool secured = false; // needs a password
};

struct WifiStatus {
  bool connected = false;
  bool connecting = false;
  std::string ssid; // the network connected to, or being tried
};

// The battery, as the device's power chip reports it.
struct Battery {
  bool present = false;    // false: no battery fitted, or no way to tell; nothing is shown
  int percent = 0;         // charge left, 0..100
  bool plugged_in = false; // on USB power (charging, or already full)
};

// A Wi-Fi password is 8 to 63 characters; an open network has none.
inline bool wifi_password_ok(const std::string& password) {
  return password.empty() || (password.size() >= 8 && password.size() <= 63);
}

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
  virtual bool speech_end(std::string& text) {
    (void)text;
    return false;
  }

  // Motion sensor calibration. Call with the device lying flat, screen up, and still for the
  // last second: it records which way the screen faces, so FaceDown and PickUp work however
  // the sensor is mounted. The result is kept across restarts.
  virtual Calibration calibrate_motion() { return Calibration::NoSensor; }

  // The battery's charge. Cheap enough to call every second: the device re-reads its power chip only every
  // few seconds.
  virtual Battery battery() { return {}; }

  // Wi-Fi. While connected, the device sets its clock from the internet. The device keeps
  // the remembered networks itself (in flash) and reconnects to them after a restart.
  virtual bool has_wifi() { return false; }
  virtual WifiStatus wifi_status() { return {}; }
  virtual void wifi_scan() {} // look for networks in the background
  virtual bool wifi_scanning() { return false; }
  virtual std::vector<WifiNetwork> wifi_networks() { return {}; }   // found by the last scan, strongest first
  virtual std::vector<std::string> wifi_remembered() { return {}; } // newest first
  // Remember a network (password "" for an open one) and connect to it now.
  virtual void wifi_join(const std::string& ssid, const std::string& password) { (void)ssid, (void)password; }
  virtual void wifi_connect(const std::string& ssid) { (void)ssid; } // connect now to a remembered network
  virtual void wifi_forget(const std::string& ssid) { (void)ssid; }

  // Persistent storage (NVS / flash on the device, a file in the simulator).
  virtual bool load(std::string& out) = 0;
  virtual bool save(const std::string& data) = 0;
  // A second slot, for a save this firmware couldn't read (see app_init), so it isn't lost when a new game starts.
  virtual bool load_backup(std::string& out) = 0;
  virtual bool save_backup(const std::string& data) = 0;
};

} // namespace hal
