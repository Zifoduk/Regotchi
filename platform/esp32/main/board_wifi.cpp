#include "board_wifi.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <sstream>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "nvs.h"

namespace board {
namespace {

const char* const TAG = "wifi";
const char* const kNvsNamespace = "wifi"; // apart from the game save ("pet")
const char* const kNvsKey = "networks";
// Local time as a POSIX TZ rule, so daylight saving happens by itself.
// UK: GMT, and BST from the last Sunday in March 01:00 to the last Sunday in October 02:00.
const char* const kTimezone = "GMT0BST,M3.5.0/1,M10.5.0";
const char* const kTimeServer = "pool.ntp.org";
constexpr size_t kMaxNetworks = 5;       // remembered
constexpr size_t kMaxFound = 12;         // shown after a scan
constexpr int kConnectTimeoutMs = 15000; // per network
constexpr int kRetryMs = 60000;          // between rounds when nothing connected

// Set by the event handler and the main loop, waited on by the Wi-Fi task.
constexpr EventBits_t kConnected = 1 << 0;    // got an IP address
constexpr EventBits_t kDisconnected = 1 << 1; // the network dropped, or an attempt failed
constexpr EventBits_t kStartOver = 1 << 2;    // the networks changed: try again from the newest
constexpr EventBits_t kScanWanted = 1 << 3;   // the Wi-Fi screen wants a list of networks

struct Network {
  std::string ssid;
  std::string password;
};

EventGroupHandle_t s_events = nullptr;
bool s_started = false; // Wi-Fi came up (if not, the RTC keeps the time on its own)
std::atomic<bool> s_time_synced{false};
std::atomic<bool> s_scanning{false};

// Shared between the Wi-Fi task and the main loop: only touch them with s_mutex locked.
std::mutex s_mutex;
std::vector<Network> s_networks; // remembered, newest first; a copy of what is in NVS
std::vector<hal::WifiNetwork> s_found;
std::string s_ssid; // the network connected to or being tried, "" if none

// Saved as text, one network per line: the name, a tab, then the password.
std::vector<Network> load_networks() {
  std::vector<Network> networks;
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READONLY, &handle) != ESP_OK) return networks;
  size_t length = 0;
  std::string text;
  if (nvs_get_str(handle, kNvsKey, nullptr, &length) == ESP_OK && length > 1) {
    text.assign(length, '\0');
    nvs_get_str(handle, kNvsKey, text.data(), &length);
    text.resize(length - 1); // drop the '\0' NVS stores at the end
  }
  nvs_close(handle);

  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    size_t tab = line.find('\t');
    if (tab != std::string::npos) networks.push_back({line.substr(0, tab), line.substr(tab + 1)});
  }
  return networks;
}

void save_networks(const std::vector<Network>& networks) {
  std::string text;
  for (const Network& network : networks) text += network.ssid + "\t" + network.password + "\n";
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READWRITE, &handle) != ESP_OK) return;
  if (nvs_set_str(handle, kNvsKey, text.c_str()) != ESP_OK || nvs_commit(handle) != ESP_OK)
    ESP_LOGE(TAG, "couldn't save the networks");
  nvs_close(handle);
}

void set_ssid(const std::string& ssid) {
  std::lock_guard<std::mutex> lock(s_mutex);
  s_ssid = ssid;
}

bool has_bits(EventBits_t bits) {
  return (xEventGroupGetBits(s_events) & bits) != 0;
}

// Runs on ESP-IDF's event task: only flip bits here, the Wi-Fi task does the work.
void on_wifi_event(void*, esp_event_base_t base, int32_t id, void* data) {
  if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    auto* event = (ip_event_got_ip_t*)data;
    ESP_LOGI(TAG, "connected, IP " IPSTR, IP2STR(&event->ip_info.ip));
    xEventGroupClearBits(s_events, kDisconnected);
    xEventGroupSetBits(s_events, kConnected);
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    xEventGroupClearBits(s_events, kConnected);
    xEventGroupSetBits(s_events, kDisconnected);
  }
}

// Runs on the SNTP task when the internet time arrives. The main loop picks it up.
void on_time_synced(struct timeval*) {
  s_time_synced = true;
}

// Tries one network. Waits until it connects, fails or times out.
bool try_connect(const Network& network) {
  wifi_config_t config = {};
  std::memcpy(config.sta.ssid, network.ssid.data(), std::min(network.ssid.size(), sizeof config.sta.ssid));
  std::memcpy(config.sta.password, network.password.data(),
              std::min(network.password.size(), sizeof config.sta.password));
  xEventGroupClearBits(s_events, kConnected | kDisconnected);
  esp_wifi_set_config(WIFI_IF_STA, &config);
  ESP_LOGI(TAG, "trying %s", network.ssid.c_str());
  set_ssid(network.ssid);
  esp_wifi_connect();

  EventBits_t bits =
      xEventGroupWaitBits(s_events, kConnected | kDisconnected, pdFALSE, pdFALSE, pdMS_TO_TICKS(kConnectTimeoutMs));
  if (bits & kConnected) return true;
  if (!(bits & kDisconnected)) { // timed out: stop trying and wait for the stop to finish
    esp_wifi_disconnect();
    xEventGroupWaitBits(s_events, kDisconnected, pdFALSE, pdFALSE, pdMS_TO_TICKS(2000));
  }
  set_ssid("");
  return false;
}

// Tries each remembered network in turn, newest first, until one connects.
void connect_to_remembered() {
  std::vector<Network> networks;
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    networks = s_networks;
  }
  for (const Network& network : networks) {
    if (has_bits(kScanWanted | kStartOver)) return; // someone is waiting on the Wi-Fi screen: see to them first
    if (try_connect(network)) return;
  }
}

void disconnect() {
  esp_wifi_disconnect();
  xEventGroupWaitBits(s_events, kDisconnected, pdFALSE, pdFALSE, pdMS_TO_TICKS(2000));
  set_ssid("");
}

int bars_of(int rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -67) return 3;
  if (rssi >= -78) return 2;
  return 1;
}

// Looks for networks (takes a few seconds). Works whether connected or not.
void scan() {
  xEventGroupClearBits(s_events, kScanWanted);
  std::vector<hal::WifiNetwork> found;
  if (esp_wifi_scan_start(nullptr, true) == ESP_OK) {
    uint16_t count = 0;
    esp_wifi_scan_get_ap_num(&count);
    std::vector<wifi_ap_record_t> records(count);
    if (count > 0) esp_wifi_scan_get_ap_records(&count, records.data());
    records.resize(count);
    std::sort(records.begin(), records.end(),
              [](const wifi_ap_record_t& a, const wifi_ap_record_t& b) { return a.rssi > b.rssi; });
    for (const wifi_ap_record_t& record : records) {
      std::string ssid((const char*)record.ssid);
      // Skip hidden networks, and the weaker access points of a network already listed.
      bool listed = std::any_of(found.begin(), found.end(), [&](const hal::WifiNetwork& n) { return n.ssid == ssid; });
      if (ssid.empty() || listed) continue;
      found.push_back({ssid, bars_of(record.rssi), record.authmode != WIFI_AUTH_OPEN});
      if (found.size() == kMaxFound) break;
    }
  }
  esp_wifi_clear_ap_list(); // free the driver's copy of the results
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_found = found;
  }
  s_scanning = false;
}

// Connects to the remembered networks and keeps connected. Also runs the scans, so that a
// scan never collides with a connection attempt (the Wi-Fi driver can't do both at once).
void wifi_task(void*) {
  for (;;) {
    if (!has_bits(kConnected)) connect_to_remembered();
    bool connected = has_bits(kConnected);
    EventBits_t wake = kScanWanted | kStartOver | (connected ? kDisconnected : 0);
    EventBits_t bits =
        xEventGroupWaitBits(s_events, wake, pdFALSE, pdFALSE, connected ? portMAX_DELAY : pdMS_TO_TICKS(kRetryMs));
    if (connected && (bits & kDisconnected)) {
      ESP_LOGI(TAG, "lost the network");
      set_ssid("");
    }
    if (bits & kScanWanted) scan();
    if (bits & kStartOver) {
      xEventGroupClearBits(s_events, kStartOver);
      if (has_bits(kConnected)) disconnect();
    }
  }
}

void start_over() {
  xEventGroupSetBits(s_events, kStartOver);
}

void remember(const std::string& ssid, const std::string& password) {
  std::lock_guard<std::mutex> lock(s_mutex);
  std::erase_if(s_networks, [&](const Network& network) { return network.ssid == ssid; });
  s_networks.insert(s_networks.begin(), {ssid, password}); // newest is tried first
  if (s_networks.size() > kMaxNetworks) s_networks.resize(kMaxNetworks);
  save_networks(s_networks);
}

} // namespace

void wifi_start() {
  setenv("TZ", kTimezone, 1);
  tzset();
  s_networks = load_networks();
  s_events = xEventGroupCreate();

  esp_netif_init();
  esp_event_loop_create_default();
  esp_netif_create_default_wifi_sta();
  wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
  if (esp_wifi_init(&init) != ESP_OK) { // no Wi-Fi is fine: the RTC keeps the time
    ESP_LOGE(TAG, "Wi-Fi failed to start");
    return;
  }
  esp_wifi_set_storage(WIFI_STORAGE_RAM); // we keep our own list in NVS
  esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_wifi_event, nullptr);
  esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, nullptr);
  esp_wifi_set_mode(WIFI_MODE_STA);
  if (esp_wifi_start() != ESP_OK) {
    ESP_LOGE(TAG, "Wi-Fi failed to start");
    return;
  }

  esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG(kTimeServer);
  sntp.sync_cb = on_time_synced;
  esp_netif_sntp_init(&sntp); // waits for a connection by itself, then syncs about once an hour

  s_started = true;
  xTaskCreate(wifi_task, "wifi", 4096, nullptr, 2, nullptr);
}

hal::WifiStatus wifi_status() {
  hal::WifiStatus status;
  if (!s_started) return status;
  std::lock_guard<std::mutex> lock(s_mutex);
  status.ssid = s_ssid;
  status.connected = has_bits(kConnected) && !s_ssid.empty();
  status.connecting = !status.connected && !s_ssid.empty();
  return status;
}

void wifi_scan() {
  if (!s_started || s_scanning) return;
  s_scanning = true;
  xEventGroupSetBits(s_events, kScanWanted);
}

bool wifi_scanning() {
  return s_scanning;
}

std::vector<hal::WifiNetwork> wifi_networks() {
  std::lock_guard<std::mutex> lock(s_mutex);
  return s_found;
}

std::vector<std::string> wifi_remembered() {
  std::lock_guard<std::mutex> lock(s_mutex);
  std::vector<std::string> names;
  for (const Network& network : s_networks) names.push_back(network.ssid);
  return names;
}

void wifi_join(const std::string& ssid, const std::string& password) {
  if (!s_started || ssid.empty() || ssid.size() > 32 || !hal::wifi_password_ok(password)) return;
  remember(ssid, password);
  start_over();
}

void wifi_connect(const std::string& ssid) {
  std::string password;
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    auto it = std::find_if(s_networks.begin(), s_networks.end(), [&](const Network& n) { return n.ssid == ssid; });
    if (it == s_networks.end()) return;
    password = it->password;
  }
  wifi_join(ssid, password); // moves it to the front, so it's tried first
}

void wifi_forget(const std::string& ssid) {
  bool current;
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    std::erase_if(s_networks, [&](const Network& network) { return network.ssid == ssid; });
    save_networks(s_networks);
    current = s_ssid == ssid;
  }
  if (current && s_started) start_over(); // drop it and try the others
}

bool wifi_take_time(pet::Time& out) {
  if (!s_time_synced.exchange(false)) return false; // read and clear in one step
  time_t now = time(nullptr);                       // SNTP has set the system clock (UTC)
  struct tm local;
  localtime_r(&now, &local); // UTC -> local, using kTimezone
  out =
      pet::make_time(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min) + local.tm_sec;
  return true;
}

} // namespace board
