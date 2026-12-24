// Freeze recovery: restarts the board if the game or the screen stops running. The case covers the buttons and
// holding PWR doesn't turn the board off (board_power.cpp), so without this a frozen board stays frozen until its
// battery runs flat, and can't fetch the update that would fix it.
#pragma once
#include "hal/hal.hpp"

namespace board {

// First thing in app_main, on the main task: from here on, start-up counts too.
void watchdog_start();
// Once the game has started, with LVGL locked: watches the screen's task as well.
void watchdog_watch_screen();
// Each time round the main loop. Does nothing if the screen's task has stopped, so the restart comes.
void watchdog_feed();
// LVGL has run since watchdog_watch_screen(), and still does.
bool watchdog_screen_alive();
// If the last restart was a freeze, a crash or a power dip: prints it, and adds a line to PET/RESTARTS.TXT on the card.
void watchdog_report_restart(hal::Platform& platform);
// `freeze` and `freeze screen` on the console: stop the main loop, or the screen's heartbeat, to test the restart.
void watchdog_test(bool screen);

} // namespace board
