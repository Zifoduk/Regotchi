// Wall clock from the PCF85063 RTC. The RTC holds local time (no timezone or
// daylight-saving rules), set over USB with the `time` console command.
#pragma once
#include "core/time_util.hpp"

namespace board {

// Reads the RTC once. If it lost power, starts from the firmware's build time.
void clock_init();

// Local time in seconds, counted from the RTC reading with the CPU timer.
pet::Time clock_now();

// Sets the RTC and the running clock.
bool clock_set(pet::Time t);

}  // namespace board
