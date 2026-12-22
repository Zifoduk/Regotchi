// Battery and USB power, from the AXP2101 power chip on the board's shared I2C bus.
#pragma once
#include "hal/hal.hpp"

namespace board {

// Finds the power chip, makes sure its fuel gauge (the battery percentage) is on, notes what turned the board on,
// and stops a long press of the PWR button from turning the board off.
void power_init();

// What turned the board on, as the power chip reports it, e.g. "USB power" or "PWR button".
const char* power_start_reason();

// The battery's charge and whether USB power is in. Re-reads the chip at most every few seconds.
hal::Battery power_battery();

} // namespace board
