// A log of the battery's charge over time, kept in flash so it survives the battery running flat. It records a
// sample every few minutes (and at start-up and when USB power comes or goes), with the voltage and screen
// brightness, so you can see how long a charge lasts and what drains it. Read it with the `batterylog` console
// command, or save it to a CSV file with `tools/esp32.sh batterylog`.
#pragma once
#include <cstdint>
#include <vector>

#include "hal/hal.hpp"

namespace board {

// Finds where the log left off. Call once at start-up, after the NVS flash and the clock are ready.
void battery_log_init();

// Takes a sample when one is due. Cheap: call it from the main loop.
void battery_log_update();

// The screen brightness in percent (0 = off), recorded with each sample.
void battery_log_set_brightness(int percent);

// Every sample, oldest first (for the Battery screen). Reads the whole log from flash.
std::vector<hal::BatterySample> battery_log_samples();

// Prints every sample, oldest first, as CSV between "[batlog] begin" and "[batlog] end" lines.
void battery_log_print();

// Deletes every sample.
void battery_log_clear();

} // namespace board
