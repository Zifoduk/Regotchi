// Hardware abstraction: everything the app needs from a device.
// platform/sim implements it with SDL2; platform/esp32 (later) with the
// Waveshare board's drivers. The display and touch are registered with LVGL
// directly by the platform, so they don't appear here.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game/time_util.hpp"
#include "hal/card_folder.hpp"

namespace hal {

enum class Motion {
  Shake,    // IMU: device shaken -> play with the cat
  FaceDown, // IMU: laid face down -> screen off
  PickUp,   // IMU: lifted / turned face up -> wake
};

enum class Calibration {
  Ok,
  NotStill,   // the device moved during the measurement
  NotUpright, // Set upright: the device was lying too flat to tell which way is up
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
  int millivolts = 0;      // the battery's voltage, 0 = not measured
};

// One entry in the battery log: the charge at a moment, and what the device was doing.
struct BatterySample {
  pet::Time time = 0;      // local seconds
  int percent = 0;         // 0..100 (only meaningful if present)
  bool present = false;    // a battery was fitted
  bool plugged_in = false; // on USB power
  bool start = false;      // the first sample after a start-up (the device was off, or the battery ran flat, before it)
  int brightness = 0;      // screen brightness in percent, 0 = off
  int millivolts = 0;      // the battery's voltage, about 6 mV steps; 0 = not measured (older samples)
};

// The memory card's size and free space.
struct CardSpace {
  uint64_t total_bytes = 0;
  uint64_t free_bytes = 0;
};

// Speech to text: where the recording begun last has got to.
enum class SpeechState {
  Idle,
  Recording,
  Working, // recorded; waiting for its words
  Heard,   // text is what was said
  Failed,  // text says why, to show
};

struct SpeechStatus {
  SpeechState state = SpeechState::Idle;
  std::string text;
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

  // Whether the picture turns to stay upright whichever way the device is held (hal/screen_turn.hpp). Off, it
  // goes back upright. A device without a motion sensor ignores it.
  virtual void set_screen_turning(bool on) { (void)on; }

  // Queue a tone; frequency 0 is a rest. Tones play one after another.
  virtual void tone(int freq_hz, int ms, int volume) = 0;

  // Play a sound clip (mono, signed 16-bit, hal::kAudioRate) over any tones, replacing
  // the clip that is playing. loop repeats it until stop_clip(). The samples must
  // stay valid while it plays (the generated clips are static).
  virtual void play_clip(const int16_t* samples, size_t count, bool loop, int volume) = 0;
  virtual void stop_clip() = 0;

  // Speech to text, for adding tasks by voice. speech_begin() starts recording and speech_end() stops; turning it
  // into words takes seconds (the board sends it to a speech server), so ask speech_status() until it is Heard or
  // Failed. speech_cancel() forgets the recording, whatever it is doing. None of them wait.
  // speech_problem() says why it can't listen now (no Wi-Fi, say), or "" when it can.
  virtual std::string speech_problem() { return "This device can't listen"; }
  virtual void speech_begin() {}
  virtual void speech_end() {}
  virtual void speech_cancel() {}
  virtual SpeechStatus speech_status() { return {}; }

  // Motion sensor calibration. Call with the device lying flat, screen up, and still for the
  // last second: it records which way the screen faces, so FaceDown and PickUp work however
  // the sensor is mounted. The result is kept across restarts.
  virtual Calibration calibrate_motion() { return Calibration::NoSensor; }

  // Set upright: call while the device is held the way that should count as straight, for the last second. From
  // then on the picture turns to keep that position upright (hal/screen_turn.hpp). Kept across restarts.
  virtual Calibration calibrate_upright() { return Calibration::NoSensor; }

  // The battery's charge. Cheap enough to call every second: the device re-reads its power chip only every
  // few seconds.
  virtual Battery battery() { return {}; }
  // The battery log, oldest first: a sample every few minutes for the last day or two (empty if the device keeps
  // none). Not cheap on the device (it reads flash): call it now and then, not on every refresh.
  virtual std::vector<BatterySample> battery_history() { return {}; }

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

  // Downloads (updates over Wi-Fi, src/ui/updates.cpp). Runs job on a network task of its own, apart from the
  // storage task, so a long download never holds up saves or art; a job hands card work to run_storage_job. Like a
  // storage job it must not touch LVGL or the game. False if it couldn't be started (then it never runs). The
  // simulator runs it straight away.
  virtual bool run_network_job(std::function<void()> job) {
    job();
    return true;
  }
  // Fetches url (http://) with a GET, from byte from to its end, handing each piece to piece as it arrives (piece
  // returns false to stop). Blocks: only from a network job. False if there is no network, the server can't be
  // reached or says no, the connection breaks, or piece stopped it; why says which.
  virtual bool http_get(const std::string& url, uint64_t from,
                        const std::function<bool(const uint8_t* data, size_t size)>& piece, std::string& why) {
    (void)url, (void)from, (void)piece;
    why = "this device can't download";
    return false;
  }

  // The memory card (hal/card_folder.hpp), or nullptr when there is none: not fitted, or it couldn't be read. The
  // device works without it. On the simulator a folder stands in for it.
  virtual const CardFolder* card() { return nullptr; }
  // Not cheap on the device (FAT counts the free clusters): call it now and then.
  virtual CardSpace card_space() { return {}; }
  // Runs job on the storage task: one job at a time, in the order given, so slow card reads and writes never hold
  // up drawing. A job must not touch LVGL or the game; it hands its result back (an atomic flag, say) for the UI to
  // pick up. The simulator runs it straight away.
  virtual void run_storage_job(std::function<void()> job) { job(); }

  // Updates (src/ui/updates.cpp). The firmware's version, as an update's manifest names it.
  virtual std::string firmware_version() { return "sim"; }
  // Writing a new firmware into the app slot that isn't running: begin, write it all in order, then finish, which
  // checks it and makes it the one to start next. False at any step (then firmware_abort()): nothing changes.
  virtual bool firmware_begin(size_t bytes) {
    (void)bytes;
    return false;
  }
  virtual bool firmware_write(const void* data, size_t bytes) {
    (void)data, (void)bytes;
    return false;
  }
  virtual bool firmware_finish() { return false; }
  // Gives up on a firmware begun but not finished: the device keeps starting the one it runs now.
  virtual void firmware_abort() {}
  // Start again (into the new firmware, after firmware_finish()).
  virtual void restart() {}
  // This firmware is new and on trial: it hasn't run long enough yet to be kept (see main_esp32.cpp).
  virtual bool firmware_on_trial() { return false; }
  // The version of the last firmware that failed its trial (the device went back to this one), or "" if none has.
  virtual std::string firmware_failed_version() { return ""; }

  // Persistent storage (NVS / flash on the device, a file in the simulator).
  virtual bool load(std::string& out) = 0;
  virtual bool save(const std::string& data) = 0;
  // A second slot, for a save this firmware couldn't read (see app_init), so it isn't lost when a new game starts.
  virtual bool load_backup(std::string& out) = 0;
  virtual bool save_backup(const std::string& data) = 0;
};

} // namespace hal
