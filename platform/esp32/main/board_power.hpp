// Battery and USB power, from the AXP2101 power chip on the board's shared I2C bus.
#pragma once
#include "hal/hal.hpp"

namespace board {

// Finds the power chip and makes sure its fuel gauge (the battery percentage) is on.
void power_init();

// The battery's charge and whether USB power is in. Re-reads the chip at most every few seconds.
hal::Battery power_battery();

} // namespace board
