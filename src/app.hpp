// The application: owns the game, the UI and the glue between them.
// A platform's main() creates the LVGL display + touch input, then calls
// app_init() once and app_loop() continuously.
#pragma once
#include "hal/hal.hpp"

void app_init(hal::Platform& platform);
void app_loop();                     // runs LVGL timers and the game tick
void app_on_motion(hal::Motion m);   // IMU gestures from the platform
void app_save_now();

// Debug hooks used by the simulator's keyboard shortcuts.
void app_debug_add_sample_task();
void app_debug_reset();
void app_debug_print_state();
