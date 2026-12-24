// Desktop simulator: the real app and UI running in an SDL2 window that
// behaves like the round 466x466 AMOLED board.
//
//   ./build/tamagotchi_sim                 interactive window (see the key help printed at start)
//   ./build/tamagotchi_sim --headless --script "wait 500; tap 233 300; shot out.bmp"
//   python3 tools/sim_watch.py             rebuild + relaunch on every source change (hot reload)
//
// Script commands (separated by ';'):
//   wait MS | tap X Y | hold X Y MS | drag X1 Y1 X2 Y2 MS | key C | advance MINUTES | shot FILE | print
//   press X Y | release   (keep a finger down across other commands, e.g. a shot while a button is held)
//   say TEXT   (the next voice recording hears TEXT instead of a canned phrase; `say -` makes it fail)
//   battery PERCENT [plugged] | battery none   (the pretend battery)
//   screen NAME (go to that page or open that overlay, e.g. "screen Weight plan")
//   wifi NAME  (the pretend Wi-Fi joins that network, as if chosen on the Wi-Fi screen)
//   tilt DEG   (turn the pretend device DEG degrees clockwise from upright; the picture turns back to stay upright)
//   tour DIR   (visit every page and overlay and save a screenshot of each in DIR; see tools/smoke_test.py)
//   update URL | update install | update server URL|none | update check   (download the update in a server folder
//              onto the card, as the board's console `update get URL` does, e.g. from tools/serve_update.py; apply
//              the update offered; set the server checked by itself; check it now)
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <netdb.h>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

#include "app.hpp"
#include "hal/asset_pack.hpp"
#include "hal/audio_mixer.hpp"
#include "hal/screen_turn.hpp"
#include "lvgl.h"

namespace {

constexpr int W = 466;  // panel resolution
constexpr int PAD = 28; // bezel around the panel in the window
constexpr int WIN = W + 2 * PAD;
constexpr uint32_t kBezel = 0xFF3A3842, kOutside = 0xFF1E1D22;

uint16_t g_fb[W * W];    // what LVGL draws: the screen the normal way up
uint16_t g_panel[W * W]; // what the panel shows: g_fb turned to stay upright (hal/screen_turn.hpp)
uint8_t g_brightness = 255;
uint32_t g_ms = 0;      // LVGL tick
double g_game_time = 0; // local seconds
double g_speed = 1;
std::string g_save_path;
std::string g_session_path; // --session: game clock, speed and window position survive a relaunch
std::string g_card_path;
std::string g_firmware_version = "sim";              // --firmware VERSION: the release it pretends to be
hal::CardFolder g_card;                              // --card DIR: the folder that stands in for the memory card
size_t g_firmware_bytes = 0, g_firmware_written = 0; // a pretend update
int g_win_x = SDL_WINDOWPOS_CENTERED, g_win_y = SDL_WINDOWPOS_CENTERED;
SDL_AudioDeviceID g_audio = 0;
hal::AudioMixer g_mixer(1800);

void audio_callback(void*, Uint8* stream, int len) {
  g_mixer.fill(reinterpret_cast<int16_t*>(stream), (size_t)len / sizeof(int16_t));
}
int g_shot_count = 0;

struct Pointer {
  int x = 0, y = 0;
  bool pressed = false;
} g_ptr;

// Pretend speech to text: a recording "hears" the next canned phrase (or the text a script gave with `say`), after
// a moment, as the board's speech server takes. `say -` makes it fail.
constexpr uint32_t kSimSpeechMs = 800;
hal::SpeechStatus g_speech;
uint32_t g_speech_ready_at = 0;
std::string g_next_speech;
int g_speech_index = 0;
const char* const kCannedSpeech[] = {
    "Call mum tomorrow at five", "Buy cat food", "Book the dentist at 9:30 tomorrow", "Water the plants tonight",
    "Reply to emails at 3 pm",
};

// Pretend Wi-Fi, so the Wi-Fi screen can be tried: a scan takes a moment and finds a few
// made-up networks, and any password connects. Remembered networks last until the simulator closes.
constexpr uint32_t kSimScanMs = 1500;
uint32_t g_wifi_scan_until = 0;
bool g_wifi_scanned = false;
std::vector<std::string> g_wifi_remembered;
std::string g_wifi_ssid; // the network "connected" to

// Downloads over plain HTTP/1.0 with a socket, so an update over Wi-Fi can be tried on the desktop with
// tools/serve_update.py. Does what the board's wifi_http_get() does (see hal::Platform::http_get).
bool sim_http_get(const std::string& url, uint64_t from, const std::function<bool(const uint8_t*, size_t)>& piece,
                  std::string& why, int redirects = 0) {
  if (url.rfind("http://", 0) != 0) {
    why = url + ": the simulator only fetches http:// addresses (the board fetches https:// too)";
    return false;
  }
  std::string rest = url.substr(7);
  size_t slash = rest.find('/');
  std::string server = rest.substr(0, slash), path = slash == std::string::npos ? "/" : rest.substr(slash);
  size_t colon = server.rfind(':');
  std::string host = server.substr(0, colon), port = colon == std::string::npos ? "80" : server.substr(colon + 1);

  addrinfo hints = {};
  hints.ai_socktype = SOCK_STREAM;
  addrinfo* found = nullptr;
  if (getaddrinfo(host.c_str(), port.c_str(), &hints, &found) != 0) {
    why = "can't find " + host;
    return false;
  }
  int fd = -1;
  for (addrinfo* at = found; at && fd < 0; at = at->ai_next) {
    fd = socket(at->ai_family, at->ai_socktype, at->ai_protocol);
    if (fd >= 0 && connect(fd, at->ai_addr, at->ai_addrlen) != 0) {
      close(fd);
      fd = -1;
    }
  }
  freeaddrinfo(found);
  if (fd < 0) {
    why = "can't reach " + url;
    return false;
  }
  timeval timeout = {10, 0}; // as the board's kHttpTimeoutMs
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  std::string request = "GET " + path + " HTTP/1.0\r\nHost: " + server + "\r\n";
  if (from > 0) request += "Range: bytes=" + std::to_string(from) + "-\r\n";
  request += "\r\n";
  bool ok = send(fd, request.data(), request.size(), 0) == (ssize_t)request.size();

  std::string head;
  char buffer[8192];
  size_t end = std::string::npos;
  while (ok && end == std::string::npos) {
    ssize_t got = recv(fd, buffer, sizeof buffer, 0);
    ok = got > 0;
    if (ok) head.append(buffer, (size_t)got);
    end = head.find("\r\n\r\n");
  }
  int status = 0;
  int64_t length = -1;
  std::string location; // where a redirect sends it
  if (ok) {
    std::sscanf(head.c_str(), "HTTP/%*s %d", &status);
    std::string lower = head.substr(0, end);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    size_t field = lower.find("\r\ncontent-length:");
    if (field != std::string::npos) length = std::atoll(lower.c_str() + field + 17);
    field = lower.find("\r\nlocation:");
    if (field != std::string::npos) {
      size_t start = head.find_first_not_of(' ', field + 11), stop = head.find("\r\n", field + 2);
      location = head.substr(start, stop - start);
    }
  }
  bool moved = status == 301 || status == 302 || status == 303 || status == 307 || status == 308;
  if (ok && moved && !location.empty()) {
    close(fd);
    if (redirects == 5) {
      why = url + ": too many redirects";
      return false;
    }
    if (location[0] == '/') location = "http://" + server + location;
    return sim_http_get(location, from, piece, why, redirects + 1);
  }
  uint64_t skip = status == 200 ? from : 0, received = 0;
  auto deliver = [&](const char* data, size_t size) {
    received += size;
    size_t dropped = (size_t)std::min<uint64_t>(skip, size);
    skip -= dropped;
    return size == dropped || piece((const uint8_t*)data + dropped, size - dropped);
  };
  if (!ok) {
    why = "can't reach " + url;
  } else if (status != 200 && !(status == 206 && from > 0)) {
    why = url + ": the server said " + std::to_string(status);
    ok = false;
  } else if (!deliver(head.data() + end + 4, head.size() - end - 4)) {
    why = url + ": stopped";
    ok = false;
  }
  while (ok) {
    ssize_t got = recv(fd, buffer, sizeof buffer, 0);
    if (got == 0) break;
    if (got < 0 || !deliver(buffer, (size_t)got)) {
      why = url + (got < 0 ? ": the connection broke" : ": stopped");
      ok = false;
    }
  }
  if (ok && length >= 0 && received != (uint64_t)length) {
    why = url + ": the connection broke";
    ok = false;
  }
  close(fd);
  return ok;
}

// Pretend battery, so the indicator can be seen: key C steps through these.
const hal::Battery kSimBatteries[] = {
    {.present = true, .percent = 80},
    {.present = true, .percent = 35},
    {.present = true, .percent = 9},
    {.present = true, .percent = 9, .plugged_in = true},
    {.present = true, .percent = 100, .plugged_in = true},
    {.present = false, .plugged_in = true}, // no battery fitted, running from USB
};
int g_battery_index = 0;
hal::Battery g_battery = kSimBatteries[0];

// Pretend tilt, so the turning screen can be tried: keys [ and ] turn the device, as if it were stood up on
// its edge and turned round. The picture follows the same way it does on the board.
float g_device_deg = 0;  // how far the device is turned clockwise from upright
bool g_turn_on = true;   // Settings > Turn screen
float g_upright_deg = 0; // Settings > Set upright: the pretend tilt that counts as straight (until the sim closes)
hal::TurnFollower g_turn;

void update_turn(float elapsed_ms) {
  float radians = (g_device_deg - g_upright_deg) * 3.14159265f / 180.0f;
  // The device turned clockwise: on its panel, gravity turns the other way.
  g_turn.step_deg = hal::kTurnCaseStepDeg;
  if (g_turn_on)
    g_turn.tilt(std::sin(radians), std::cos(radians));
  else
    g_turn.target = 0;
  g_turn.advance(elapsed_ms);
}

// The picture as the panel shows it.
const uint16_t* panel_picture() {
  if (g_turn.angle == 0) return g_fb;
  hal::turn_band(g_fb, g_turn.angle, 0, 0, W - 1, W - 1, g_panel);
  return g_panel;
}

// A pretend battery log ending at the pretend battery's charge now, worked out backwards from it: a day of use
// (screen on now and then, dimmed in between, off at night) and a charge before it, so the Battery screen has
// something to show.
std::vector<hal::BatterySample> sim_battery_history() {
  std::vector<hal::BatterySample> samples;
  if (!g_battery.present) return samples;
  const pet::Time kStep = 5 * pet::kMinute;
  const int kSamples = 30 * 12; // 30 hours
  pet::Time now = (pet::Time)g_game_time;
  float percent = (float)g_battery.percent;
  bool charging = g_battery.plugged_in;
  for (int i = 0; i < kSamples; i++) {
    pet::Time time = now - i * kStep;
    int minute = pet::minute_of_day(time);
    bool night = minute < 8 * 60 || minute >= 23 * 60;
    int brightness = charging ? 82 : night ? 0 : (minute / 20) % 3 == 0 ? 82 : 2;
    samples.push_back({.time = time,
                       .percent = (int)std::lround(percent),
                       .present = true,
                       .plugged_in = charging,
                       .brightness = brightness});
    // One step further back in time: before a charge the battery was lower, before use it was higher.
    if (charging) {
      percent -= 3.0f; // about 36% an hour
      if (percent <= 15) charging = false;
    } else {
      percent += brightness == 82 ? 1.0f : brightness > 0 ? 0.35f : 0.15f;
      if (percent >= 100) percent = 100, charging = true;
    }
    percent = std::max(percent, 0.0f);
  }
  std::reverse(samples.begin(), samples.end());
  return samples;
}

class SimPlatform : public hal::Platform {
 public:
  pet::Time local_time() override { return (pet::Time)g_game_time; }
  void set_brightness(uint8_t level) override { g_brightness = level; }
  void set_screen_turning(bool on) override { g_turn_on = on; }

  hal::Calibration calibrate_motion() override {
    std::printf("[sim] motion sensor calibrated (nothing to measure in the simulator)\n");
    return hal::Calibration::Ok;
  }

  hal::Calibration calibrate_upright() override {
    g_upright_deg = g_device_deg;
    std::printf("[sim] upright is now the device turned %.0f degrees\n", g_device_deg);
    return hal::Calibration::Ok;
  }

  // The mixer runs on SDL's audio thread (audio_callback), so lock the device to talk to it.
  // Before the device opens (app_init runs first) there is no audio thread yet: requests
  // go straight to the mixer and play once it opens, e.g. an alarm still ringing at launch.
  void tone(int hz, int ms, int volume) override {
    with_mixer([&] { g_mixer.add_tone(hz, ms, volume); });
  }
  void play_clip(const int16_t* samples, size_t count, bool loop, int volume) override {
    with_mixer([&] { g_mixer.play_clip(samples, count, loop, volume); });
  }
  void stop_clip() override {
    with_mixer([] { g_mixer.stop_clip(); });
  }

  template <class F> static void with_mixer(F f) {
    if (g_audio) SDL_LockAudioDevice(g_audio);
    f();
    if (g_audio) SDL_UnlockAudioDevice(g_audio);
  }

  hal::Battery battery() override { return g_battery; }
  std::vector<hal::BatterySample> battery_history() override { return sim_battery_history(); }

  bool has_wifi() override { return true; }
  hal::WifiStatus wifi_status() override { return {.connected = !g_wifi_ssid.empty(), .ssid = g_wifi_ssid}; }
  void wifi_scan() override {
    g_wifi_scan_until = g_ms + kSimScanMs;
    g_wifi_scanned = true;
  }
  bool wifi_scanning() override { return g_ms < g_wifi_scan_until; }
  std::vector<hal::WifiNetwork> wifi_networks() override {
    if (!g_wifi_scanned || wifi_scanning()) return {};
    return {{"Home WiFi", 4, true}, {"Neighbours 5G", 2, true}, {"Cafe Guest", 1, false}};
  }
  std::vector<std::string> wifi_remembered() override { return g_wifi_remembered; }
  void wifi_join(const std::string& ssid, const std::string& password) override {
    std::printf("[sim] joining %s (password %zu characters)\n", ssid.c_str(), password.size());
    std::erase(g_wifi_remembered, ssid);
    g_wifi_remembered.insert(g_wifi_remembered.begin(), ssid);
    g_wifi_ssid = ssid;
  }
  void wifi_connect(const std::string& ssid) override { g_wifi_ssid = ssid; }
  bool http_get(const std::string& url, uint64_t from, const std::function<bool(const uint8_t*, size_t)>& piece,
                std::string& why) override {
    return sim_http_get(url, from, piece, why);
  }
  void wifi_forget(const std::string& ssid) override {
    std::erase(g_wifi_remembered, ssid);
    if (g_wifi_ssid == ssid) g_wifi_ssid.clear();
  }

  std::string speech_problem() override { return ""; }
  void speech_begin() override {
    g_speech = {hal::SpeechState::Recording, ""};
    std::printf("[sim] listening...\n");
  }
  void speech_end() override {
    if (g_speech.state != hal::SpeechState::Recording) return;
    g_speech.state = hal::SpeechState::Working;
    g_speech_ready_at = lv_tick_get() + kSimSpeechMs;
  }
  void speech_cancel() override { g_speech = {}; }
  hal::SpeechStatus speech_status() override {
    if (g_speech.state != hal::SpeechState::Working || lv_tick_get() < g_speech_ready_at) return g_speech;
    std::string text = g_next_speech;
    g_next_speech.clear();
    if (text == "-") return g_speech = {hal::SpeechState::Failed, "Can't reach the voice server"};
    if (text.empty()) {
      int n = (int)(sizeof kCannedSpeech / sizeof kCannedSpeech[0]);
      text = kCannedSpeech[g_speech_index++ % n];
    }
    std::printf("[sim] heard \"%s\"\n", text.c_str());
    return g_speech = {hal::SpeechState::Heard, text};
  }

  // Updates: the simulator takes the firmware and throws it away; "restarting" only says so.
  std::string firmware_version() override { return g_firmware_version; }
  bool firmware_begin(size_t bytes) override {
    g_firmware_bytes = bytes;
    g_firmware_written = 0;
    return true;
  }
  bool firmware_write(const void*, size_t bytes) override {
    g_firmware_written += bytes;
    return g_firmware_written <= g_firmware_bytes;
  }
  bool firmware_finish() override { return g_firmware_written == g_firmware_bytes; }
  void restart() override { std::printf("[sim] restarting into the new firmware (%zu bytes)\n", g_firmware_written); }

  const hal::CardFolder* card() override { return g_card.ready() ? &g_card : nullptr; }
  hal::CardSpace card_space() override {
    struct statvfs info;
    if (!g_card.ready() || statvfs(g_card_path.c_str(), &info) != 0) return {};
    return {(uint64_t)info.f_blocks * info.f_frsize, (uint64_t)info.f_bavail * info.f_frsize};
  }

  bool load(std::string& out) override { return read_file(g_save_path, out); }
  bool save(const std::string& data) override { return write_file(g_save_path, data); }
  // The backup sits next to the save: sim_save.txt.backup
  bool load_backup(std::string& out) override { return read_file(backup_path(), out); }
  bool save_backup(const std::string& data) override { return write_file(backup_path(), data); }

 private:
  static std::string backup_path() { return g_save_path.empty() ? "" : g_save_path + ".backup"; }

  static bool read_file(const std::string& path, std::string& out) {
    if (path.empty()) return false;
    std::ifstream f(path);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
  }

  static bool write_file(const std::string& path, const std::string& data) {
    if (path.empty()) return true;
    std::string tmp = path + ".tmp";
    {
      std::ofstream f(tmp, std::ios::trunc);
      if (!(f << data)) return false;
    }
    return std::rename(tmp.c_str(), path.c_str()) == 0;
  }
};

SimPlatform g_platform;

// ------------------------------------------------------------------ LVGL glue

uint32_t tick_cb() {
  return g_ms;
}

void flush_cb(lv_display_t* disp, const lv_area_t* area, uint8_t* px) {
  int w = lv_area_get_width(area);
  const uint16_t* src = (const uint16_t*)px;
  for (int y = area->y1; y <= area->y2; y++)
    std::memcpy(&g_fb[y * W + area->x1], src + (size_t)(y - area->y1) * w, (size_t)w * 2);
  lv_display_flush_ready(disp);
}

void read_cb(lv_indev_t*, lv_indev_data_t* data) {
  int x = g_ptr.x, y = g_ptr.y;
  hal::turn_touch(g_turn.angle, x, y); // the finger is on the turned panel; LVGL thinks upright
  data->point.x = (int32_t)x;
  data->point.y = (int32_t)y;
  data->state = g_ptr.pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void lvgl_setup() {
  lv_init();
  lv_tick_set_cb(tick_cb);
  lv_display_t* disp = lv_display_create(W, W);
  static uint8_t buf1[W * 80 * 2], buf2[W * 80 * 2];
  lv_display_set_buffers(disp, buf1, buf2, sizeof buf1, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush_cb);
  lv_indev_t* indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, read_cb);
}

// ------------------------------------------------------------------ time, keys, screenshots

void advance_game(double seconds) {
  g_game_time += seconds;
}

const char* speed_name() {
  return g_speed >= 600 ? "x600" : g_speed >= 60 ? "x60" : "x1";
}

void save_bmp(const char* path) {
  lv_refr_now(nullptr);
  const uint16_t* panel = panel_picture();
  const int row = (W * 3 + 3) & ~3;
  std::vector<uint8_t> px((size_t)row * W, 0);
  const double r = W / 2.0;
  for (int y = 0; y < W; y++) {
    for (int x = 0; x < W; x++) {
      uint8_t* p = &px[(size_t)(W - 1 - y) * row + x * 3];
      double dx = x + 0.5 - r, dy = y + 0.5 - r;
      if (dx * dx + dy * dy > r * r) { // invisible on the round panel
        p[0] = kOutside & 0xFF;
        p[1] = (kOutside >> 8) & 0xFF;
        p[2] = (kOutside >> 16) & 0xFF;
        continue;
      }
      uint16_t c = panel[y * W + x];
      int R = ((c >> 11) & 0x1F) * 255 / 31, G = ((c >> 5) & 0x3F) * 255 / 63, Bc = (c & 0x1F) * 255 / 31;
      p[0] = (uint8_t)(Bc * g_brightness / 255);
      p[1] = (uint8_t)(G * g_brightness / 255);
      p[2] = (uint8_t)(R * g_brightness / 255);
    }
  }
  uint8_t hdr[54] = {'B', 'M'};
  auto put32 = [&](int off, uint32_t v) { std::memcpy(hdr + off, &v, 4); };
  put32(2, 54 + (uint32_t)px.size());
  put32(10, 54);
  put32(14, 40);
  put32(18, W);
  put32(22, W);
  hdr[26] = 1;
  hdr[28] = 24;
  put32(34, (uint32_t)px.size());
  std::ofstream f(path, std::ios::binary);
  f.write((const char*)hdr, 54);
  f.write((const char*)px.data(), (std::streamsize)px.size());
  std::printf("[sim] screenshot %s\n", path);
}

void handle_key(char c) {
  switch (c) {
  case 's':
    app_on_motion(hal::Motion::Shake);
    break;
  case 'f':
    app_on_motion(hal::Motion::FaceDown);
    break;
  case 'u':
    app_on_motion(hal::Motion::PickUp);
    break;
  case 'g':
    advance_game(600);
    break;
  case 'h':
    advance_game(3600);
    break;
  case 'd':
    advance_game(86400);
    break;
  case 'w':
    advance_game(7 * 86400);
    break;
  case 'm':
    g_speed = g_speed < 60 ? 60 : g_speed < 600 ? 600 : 1;
    std::printf("[sim] game speed %s\n", speed_name());
    break;
  case 'n':
    app_debug_add_sample_task();
    break;
  case 'a':
    app_debug_ring_alarm();
    break;
  case 'b':
    app_restore_backup();
    break;
  case 'c':
    g_battery_index = (g_battery_index + 1) % (int)(sizeof(kSimBatteries) / sizeof(kSimBatteries[0]));
    g_battery = kSimBatteries[g_battery_index];
    std::printf("[sim] battery %s%d%%%s\n", g_battery.present ? "" : "none, ", g_battery.percent,
                g_battery.plugged_in ? ", plugged in" : "");
    break;
  case 'r':
    app_debug_reset();
    break;
  case 'p':
    app_debug_print_state();
    break;
  case '[':
  case ']':
    // One side of the case at a time.
    g_device_deg = hal::turn_wrap(g_device_deg + (c == ']' ? hal::kTurnCaseSideDeg : -hal::kTurnCaseSideDeg));
    std::printf("[sim] device turned %.0f degrees\n", g_device_deg);
    break;
  case 'x': {
    char name[64];
    std::snprintf(name, sizeof name, "screenshot_%d.bmp", ++g_shot_count);
    save_bmp(name);
    break;
  }
  default:
    break;
  }
}

void print_help() {
  std::printf("Tamagotchi simulator\n"
              "  mouse         touch (click, drag to swipe pages, stroke the cat to pet)\n"
              "  S             shake\n"
              "  F / U         lay face down (screen off) / pick up\n"
              "  G / H / D / W skip ahead 10 min / 1 hour / 1 day / 1 week\n"
              "  M             game speed x1 -> x60 -> x600\n"
              "  N             add a sample task      P  print state\n"
              "  A             ring the alarm now     B  swap the game and the backup save\n"
              "  C             change the pretend battery (charge, plugged in)\n"
              "  [ / ]         turn the device one side of its case left / right (the picture turns to stay upright)\n"
              "  (New task: hold the mic button; the simulator hears a canned phrase)\n"
              "  R             reset to a new game    X  screenshot (BMP)\n"
              "  Esc           quit (state is saved to %s)\n\n",
              g_save_path.empty() ? "nowhere" : g_save_path.c_str());
}

// ------------------------------------------------------------------ the memory card

// The build makes the asset pack (tools/make_pack.py). Put it on the pretend card when it is missing there or has
// changed, the way an update will on the board.
void install_pack() {
#ifdef PET_PACK_FILE
  std::ifstream built(PET_PACK_FILE, std::ios::binary);
  if (!built) return;
  std::string data((std::istreambuf_iterator<char>(built)), std::istreambuf_iterator<char>());
  std::string on_card;
  if (g_card.read(hal::kPackPath, on_card) && on_card == data) return;
  if (g_card.write(hal::kPackPath, data))
    std::printf("[sim] put the asset pack on the card (%s)\n", g_card_path.c_str());
#endif
}

// ------------------------------------------------------------------ session (hot reload)

// The watcher in tools/sim_watch.py restarts the simulator after every rebuild. The game itself is
// in the save file; this keeps what is not: the (possibly skipped-ahead) clock, the speed, the window.
void load_session() {
  std::ifstream f(g_session_path);
  double game_time = 0, real_time = 0, speed = 1;
  int x = 0, y = 0;
  if (!(f >> game_time >> real_time >> speed >> x >> y)) return;
  double away = std::max(0.0, (double)std::time(nullptr) - real_time); // time spent rebuilding
  g_game_time = game_time + away * speed;
  g_speed = speed;
  g_win_x = x;
  g_win_y = y;
}

void save_session(SDL_Window* win) {
  if (g_session_path.empty()) return;
  int x = g_win_x, y = g_win_y;
  SDL_GetWindowPosition(win, &x, &y);
  std::ofstream f(g_session_path, std::ios::trunc);
  char buf[128];
  std::snprintf(buf, sizeof buf, "%.3f %lld %g %d %d\n", g_game_time, (long long)std::time(nullptr), g_speed, x, y);
  f << buf;
}

// ------------------------------------------------------------------ headless

// "Weight plan" -> "weight_plan", for screenshot file names.
std::string file_name(const std::string& screen_name) {
  std::string name;
  for (char c : screen_name) name += std::isalnum((unsigned char)c) ? (char)std::tolower((unsigned char)c) : '_';
  return name;
}

void step(int ms) {
  for (int t = 0; t < ms; t += 5) {
    g_ms += 5;
    g_game_time += 0.005 * g_speed;
    update_turn(5);
    app_loop();
  }
}

int run_script(const std::string& script) {
  std::stringstream all(script);
  std::string cmd;
  while (std::getline(all, cmd, ';')) {
    std::istringstream in(cmd);
    std::string op;
    if (!(in >> op)) continue;
    if (op == "wait") {
      int ms = 0;
      in >> ms;
      step(ms);
    } else if (op == "tap" || op == "hold") {
      int ms = op == "tap" ? 60 : 0;
      in >> g_ptr.x >> g_ptr.y;
      if (op == "hold") in >> ms;
      g_ptr.pressed = true;
      step(ms);
      g_ptr.pressed = false;
      step(150);
    } else if (op == "press") {
      in >> g_ptr.x >> g_ptr.y;
      g_ptr.pressed = true;
      step(30);
    } else if (op == "release") {
      g_ptr.pressed = false;
      step(150);
    } else if (op == "drag") {
      int x1, y1, x2, y2, ms;
      in >> x1 >> y1 >> x2 >> y2 >> ms;
      g_ptr = {x1, y1, true};
      step(30);
      int n = std::max(1, ms / 10);
      for (int i = 1; i <= n; i++) {
        g_ptr.x = x1 + (x2 - x1) * i / n;
        g_ptr.y = y1 + (y2 - y1) * i / n;
        step(10);
      }
      g_ptr.pressed = false;
      step(600);
    } else if (op == "key") {
      std::string k;
      in >> k;
      handle_key((char)std::tolower(k[0]));
      step(50);
    } else if (op == "advance") {
      double minutes = 0;
      in >> minutes;
      advance_game(minutes * 60);
      step(1100); // let the game tick see the new time
    } else if (op == "shot") {
      std::string path;
      in >> path;
      save_bmp(path.c_str());
    } else if (op == "say") {
      std::getline(in, g_next_speech);
      g_next_speech.erase(0, g_next_speech.find_first_not_of(' '));
    } else if (op == "battery") {
      std::string percent, plugged;
      in >> percent >> plugged;
      g_battery = {
          .present = percent != "none", .percent = std::atoi(percent.c_str()), .plugged_in = plugged == "plugged"};
    } else if (op == "wifi") {
      std::string name;
      std::getline(in, name);
      g_wifi_ssid = name.substr(name.find_first_not_of(' ') == std::string::npos ? 0 : name.find_first_not_of(' '));
    } else if (op == "tilt") {
      in >> g_device_deg;
    } else if (op == "print") {
      app_debug_print_state();
    } else if (op == "assets") {
      std::printf("%s\n", app_debug_assets().c_str());
    } else if (op == "screen") {
      std::string name;
      std::getline(in, name);
      name.erase(0, name.find_first_not_of(' '));
      name.erase(name.find_last_not_of(' ') + 1);
      if (!app_debug_show(name)) {
        std::fprintf(stderr, "[sim] no page or overlay called \"%s\"\n", name.c_str());
        return 1;
      }
      step(800);
    } else if (op == "update") {
      std::string what;
      in >> what;
      if (what == "install") {
        if (!app_update_install()) std::printf("[sim] no update is offered\n");
      } else if (what == "server") {
        std::string url;
        in >> url;
        app_update_set_server(url == "none" ? "" : url);
      } else if (what == "check") {
        app_update_check();
      } else {
        app_update_download(what); // the simulator downloads it there and then
      }
      std::printf("[sim] update %s\n", app_update_status().c_str());
      step(800);
    } else if (op == "tour") {
      std::string dir;
      in >> dir;
      for (const std::string& name : app_debug_screens()) {
        app_debug_show(name);
        step(800); // let the page slide into place
        std::printf("[sim] tour: %s\n", name.c_str());
        save_bmp((dir + "/" + file_name(name) + ".bmp").c_str());
      }
      app_debug_show("Home");
      step(800);
    } else {
      std::fprintf(stderr, "[sim] unknown script command: %s\n", op.c_str());
      return 1;
    }
  }
  app_save_now();
  return 0;
}

// ------------------------------------------------------------------ window

SDL_Texture* make_mask(SDL_Renderer* r) {
  SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, WIN, WIN, 32, SDL_PIXELFORMAT_ARGB8888);
  uint32_t* p = (uint32_t*)s->pixels;
  const double c = WIN / 2.0, rad = W / 2.0;
  for (int y = 0; y < WIN; y++)
    for (int x = 0; x < WIN; x++) {
      double d = std::hypot(x + 0.5 - c, y + 0.5 - c);
      p[y * (s->pitch / 4) + x] = d <= rad ? 0x00000000 : d <= rad + 5 ? kBezel : kOutside;
    }
  SDL_Texture* t = SDL_CreateTextureFromSurface(r, s);
  SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
  SDL_FreeSurface(s);
  return t;
}

int run_window(int zoom) {
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
    std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }
  SDL_AudioSpec want{}, have{};
  want.freq = hal::kAudioRate;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 512; // ~23 ms: how quickly a new sound or a stop is heard
  want.callback = audio_callback;
  g_audio = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
  if (g_audio) SDL_PauseAudioDevice(g_audio, 0);

  SDL_Window* win = SDL_CreateWindow("Tamagotchi sim", g_win_x, g_win_y, WIN * zoom, WIN * zoom, 0);
  SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  SDL_RenderSetLogicalSize(ren, WIN, WIN);
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
  SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, W, W);
  SDL_Texture* mask = make_mask(ren);

  print_help();
  uint32_t last = SDL_GetTicks(), last_title = 0;
  bool running = true;
  while (running) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      switch (e.type) {
      case SDL_QUIT:
        running = false;
        break;
      case SDL_MOUSEMOTION:
        g_ptr.x = e.motion.x - PAD;
        g_ptr.y = e.motion.y - PAD;
        break;
      case SDL_MOUSEBUTTONDOWN:
      case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT) {
          g_ptr.x = e.button.x - PAD;
          g_ptr.y = e.button.y - PAD;
          g_ptr.pressed = e.type == SDL_MOUSEBUTTONDOWN;
        }
        break;
      case SDL_KEYDOWN:
        if (e.key.repeat) break;
        if (e.key.keysym.sym == SDLK_ESCAPE)
          running = false;
        else if (e.key.keysym.sym < 128)
          handle_key((char)std::tolower((int)e.key.keysym.sym));
        break;
      }
    }

    uint32_t t = SDL_GetTicks();
    uint32_t dt = t - last;
    last = t;
    g_ms += dt;
    g_game_time += dt / 1000.0 * g_speed;
    update_turn((float)dt);
    app_loop();

    SDL_UpdateTexture(tex, nullptr, panel_picture(), W * 2);
    SDL_SetTextureColorMod(tex, g_brightness, g_brightness, g_brightness);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_Rect dst{PAD, PAD, W, W};
    SDL_RenderCopy(ren, tex, nullptr, &dst);
    SDL_RenderCopy(ren, mask, nullptr, nullptr);
    SDL_RenderPresent(ren);

    if (t - last_title > 500) {
      last_title = t;
      pet::Time gt = (pet::Time)g_game_time;
      int y, mo, d, m = pet::minute_of_day(gt);
      pet::date_of(gt, y, mo, d);
      char title[96];
      std::snprintf(title, sizeof title, "Tamagotchi sim  -  %04d-%02d-%02d %02d:%02d  (%s)", y, mo, d, m / 60, m % 60,
                    speed_name());
      SDL_SetWindowTitle(win, title);
    }
    SDL_Delay(4);
  }
  app_save_now();
  save_session(win);
  SDL_Quit();
  return 0;
}

} // namespace

int main(int argc, char** argv) {
  bool headless = false, fresh = false;
  std::string script, start;
  int zoom = 1;
  bool save_given = false, card_given = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--headless")
      headless = true;
    else if (a == "--script")
      script = next();
    else if (a == "--start")
      start = next();
    else if (a == "--save") {
      g_save_path = next();
      save_given = true;
    } else if (a == "--fresh")
      fresh = true;
    else if (a == "--card") {
      g_card_path = next();
      card_given = true;
    } else if (a == "--firmware")
      g_firmware_version = next();
    else if (a == "--session")
      g_session_path = next();
    else if (a == "--zoom")
      zoom = std::max(1, std::atoi(next().c_str()));
    else if (a == "--speed")
      g_speed = std::atof(next().c_str());
    else {
      std::printf("usage: %s [--headless --script CMDS] [--start \"YYYY-MM-DD HH:MM\"] [--save FILE] [--fresh]"
                  " [--card DIR] [--firmware VERSION] [--zoom N] [--speed N] [--session FILE]\n",
                  argv[0]);
      return a == "--help" ? 0 : 1;
    }
  }
  if (!save_given && !headless) g_save_path = "sim_save.txt";
  if (fresh && !g_save_path.empty()) std::remove(g_save_path.c_str());
  // The memory card: a folder, made if it isn't there. The headless runs have none unless given one, so the smoke
  // test also covers a device without a card.
  if (!card_given && !headless) g_card_path = "sim_card";
  if (!g_card_path.empty()) {
    mkdir(g_card_path.c_str(), 0755);
    g_card.set_root(g_card_path);
    install_pack();
    if (fresh)
      for (const char* path : {"PET/SAVE.TXT", "PET/SAVE.BAK"}) g_card.remove(path); // and any cut-short writes
  }

  int y, mo, d, h, mi;
  if (!start.empty() && std::sscanf(start.c_str(), "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi) == 5) {
    g_game_time = (double)pet::make_time(y, mo, d, h, mi);
  } else {
    std::time_t now = std::time(nullptr);
    std::tm lt{};
    localtime_r(&now, &lt);
    g_game_time = (double)(now + lt.tm_gmtoff);
  }
  if (!headless && !g_session_path.empty()) load_session();

  lvgl_setup();
  app_init(g_platform);
  if (headless) return run_script(script);
  return run_window(zoom);
}
