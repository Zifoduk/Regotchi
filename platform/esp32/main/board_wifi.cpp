#include "board_wifi.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <sstream>
#include <vector>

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
constexpr int kMaxNetworks = 5;
constexpr int kConnectTimeoutMs = 15000; // per network
constexpr int kRetryMs = 60000;          // between rounds when nothing connected

// Set by the event handler, waited on by the Wi-Fi task.
constexpr EventBits_t kConnected = 1 << 0;    // got an IP address
constexpr EventBits_t kDisconnected = 1 << 1; // the network dropped, or an attempt failed
constexpr EventBits_t kListChanged = 1 << 2;  // a network was added: try again now

struct Network {
  std::string ssid;
  std::string password;
};

EventGroupHandle_t s_events = nullptr;
std::atomic<bool> s_time_synced{false};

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

bool save_networks(const std::vector<Network>& networks) {
  std::string text;
  for (const Network& network : networks) text += network.ssid + "\t" + network.password + "\n";
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;
  bool ok = nvs_set_str(handle, kNvsKey, text.c_str()) == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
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
  esp_wifi_connect();

  EventBits_t bits =
      xEventGroupWaitBits(s_events, kConnected | kDisconnected, pdFALSE, pdFALSE, pdMS_TO_TICKS(kConnectTimeoutMs));
  if (bits & kConnected) return true;
  if (!(bits & kDisconnected)) { // timed out: stop trying and wait for the stop to finish
    esp_wifi_disconnect();
    xEventGroupWaitBits(s_events, kDisconnected, pdFALSE, pdFALSE, pdMS_TO_TICKS(2000));
  }
  return false;
}

// Tries each remembered network in turn (newest first). When one connects, waits until it drops.
void wifi_task(void*) {
  for (;;) {
    for (const Network& network : load_networks()) {
      if (!try_connect(network)) continue;
      xEventGroupWaitBits(s_events, kDisconnected, pdFALSE, pdFALSE, portMAX_DELAY);
      ESP_LOGI(TAG, "lost %s", network.ssid.c_str());
      break;
    }
    // Wait a while before the next round, or less if a network is added in the meantime.
    xEventGroupWaitBits(s_events, kListChanged, pdTRUE, pdFALSE, pdMS_TO_TICKS(kRetryMs));
  }
}

bool same_ssid(const Network& network, const std::string& ssid) {
  return network.ssid == ssid;
}

} // namespace

void wifi_start() {
  setenv("TZ", kTimezone, 1);
  tzset();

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

  xTaskCreate(wifi_task, "wifi", 4096, nullptr, 2, nullptr);
}

bool wifi_add(const std::string& ssid, const std::string& password) {
  if (ssid.empty() || ssid.size() > 32 || password.size() < 8 || password.size() > 63) return false;
  std::vector<Network> networks = load_networks();
  std::erase_if(networks, [&](const Network& network) { return same_ssid(network, ssid); });
  networks.insert(networks.begin(), {ssid, password}); // newest is tried first
  if ((int)networks.size() > kMaxNetworks) networks.resize(kMaxNetworks);
  if (!save_networks(networks)) return false;
  if (s_events) xEventGroupSetBits(s_events, kListChanged);
  return true;
}

bool wifi_forget(const std::string& ssid) {
  std::vector<Network> networks = load_networks();
  if (std::erase_if(networks, [&](const Network& network) { return same_ssid(network, ssid); }) == 0) return false;
  return save_networks(networks);
}

void wifi_print() {
  bool connected = s_events && (xEventGroupGetBits(s_events) & kConnected);
  std::printf("[wifi] %s\n", connected ? "connected" : "not connected");
  for (const Network& network : load_networks()) std::printf("[wifi]   %s\n", network.ssid.c_str());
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
