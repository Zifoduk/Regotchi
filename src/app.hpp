// The application: owns the game, the UI and the glue between them.
// A platform's main() creates the LVGL display + touch input, then calls
// app_init() once and app_loop() continuously. A platform whose LVGL already runs on its own task (the
// board) calls app_update() instead, so LVGL is only ever run from that one task.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "hal/hal.hpp"

void app_init(hal::Platform& platform);
void app_loop();                   // runs LVGL timers, then app_update()
void app_update();                 // brightness, going home when idle, saving (LVGL must be locked)
void app_on_motion(hal::Motion m); // IMU gestures from the platform
void app_save_now();
uint32_t app_save_number(); // the "stored N" of the newest save (src/save_store.hpp)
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
std::string app_debug_assets();                      // the art: what is loaded from the memory card
void app_debug_wake();             // light the screen as a reminder does (not a pick-up: no ceremony comes up)
void app_debug_show_room(bool on); // Home's room items shown or hidden (to time drawing them)

// Updates over Wi-Fi, started from the board's console for now (src/ui/updates.hpp). Later the device will check a
// server by itself.
void app_update_download(const std::string& url); // fetch the update in that server folder onto the card, then offer it
std::string app_update_status();                  // how the download is going, or how the last one ended
bool app_update_install();                        // apply the update offered, as the Update overlay's button does
void app_update_set_server(const std::string& url); // the server the device checks by itself ("" for none)
void app_update_check();                            // check that server now, as Settings' "Check now" does
