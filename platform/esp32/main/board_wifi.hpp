// Wi-Fi and internet time. Remembers a few networks (in NVS) and keeps trying them in the
// background. Once connected, fetches the time over SNTP (about once an hour) for the RTC.
// Networks are chosen on the Wi-Fi screen (ui/overlays/wifi.cpp), through hal::Platform.
// Also downloads over HTTP and HTTPS, for updates (hal::Platform::run_network_job and http_get), and sends
// recordings to the speech server (board_voice.cpp).
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game/time_util.hpp"
#include "hal/hal.hpp"

namespace board {

// Starts Wi-Fi, internet time and the task that connects to remembered networks.
void wifi_start();

// What hal::Platform's wifi_... functions do on the board (see hal.hpp).
hal::WifiStatus wifi_status();
void wifi_scan();
bool wifi_scanning();
std::vector<hal::WifiNetwork> wifi_networks();
std::vector<std::string> wifi_remembered();
void wifi_join(const std::string& ssid, const std::string& password);
void wifi_connect(const std::string& ssid);
void wifi_forget(const std::string& ssid);

// What hal::Platform's run_network_job and http_get do on the board (see hal.hpp). The network task is started for
// each job and ends with it, so its stack takes internal RAM only while a download runs.
bool network_run_job(std::function<void()> job);
bool wifi_http_get(const std::string& url, uint64_t from, const std::function<bool(const uint8_t*, size_t)>& piece,
                   std::string& why);

// A POST over HTTP or HTTPS. Blocks: only from a network job.
struct HttpPost {
  struct Part {
    const void* data;
    size_t size;
  };
  std::string url;
  std::string content_type;
  std::string bearer;     // sent as "Authorization: Bearer ...", unless empty
  std::vector<Part> body; // sent one after another
  int timeout_ms = 10000; // gives up when the server says nothing for this long
  size_t reply_max = 0;   // bytes of the answer to keep
};
// Returns the server's status (200 is good) with its answer in reply, or 0 if it can't be reached: why says why.
int wifi_http_post(const HttpPost& post, std::string& reply, std::string& why);

// True once after each internet time sync, with out set to the local time. Main loop only.
bool wifi_take_time(pet::Time& out);

} // namespace board
