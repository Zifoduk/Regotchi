// Wi-Fi and internet time. Remembers a few networks (in NVS) and keeps trying them in the
// background. Once connected, fetches the time over SNTP (about once an hour) for the RTC.
#pragma once
#include <string>

#include "game/time_util.hpp"

namespace board {

// Starts Wi-Fi, internet time and the task that connects to remembered networks.
void wifi_start();

// Remembers a network (or replaces its password) and tries it straight away.
bool wifi_add(const std::string& ssid, const std::string& password);

// Forgets a network. False if it wasn't remembered.
bool wifi_forget(const std::string& ssid);

// Prints whether we're connected and the remembered network names (never the passwords).
void wifi_print();

// True once after each internet time sync, with out set to the local time. Main loop only.
bool wifi_take_time(pet::Time& out);

} // namespace board
