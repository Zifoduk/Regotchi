// The application: owns the game, the UI and the glue between them.
// A platform's main() creates the LVGL display + touch input, then calls
// app_init() once and app_loop() continuously. A platform whose LVGL already runs on its own task (the
// board) calls app_update() instead, so LVGL is only ever run from that one task.
#pragma once
#include <string>
#include <vector>

#include "hal/hal.hpp"

void app_init(hal::Platform& platform);
void app_loop();                   // runs LVGL timers, then app_update()
void app_update();                 // brightness, going home when idle, saving (LVGL must be locked)
void app_on_motion(hal::Motion m); // IMU gestures from the platform
void app_save_now();
// Swap the game for the backup: a save that couldn't be read at start-up (see app_init). Restoring again swaps
// them back. False, and nothing changes, if there is no backup or this firmware can't read it.
bool app_restore_backup();

// Debug hooks used by the simulator's keyboard shortcuts.
void app_debug_add_sample_task();
void app_debug_reset();
void app_debug_print_state();
void app_debug_ring_alarm();                         // the alarm starts ringing within a second
std::vector<std::string> app_debug_screens();        // every page and overlay you can open, by name
bool app_debug_show(const std::string& screen_name); // go to that page or open that overlay
