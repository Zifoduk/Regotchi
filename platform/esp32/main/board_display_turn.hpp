// Turns the picture on the panel so it stays upright whichever way the board is held (src/hal/screen_turn.hpp).
#pragma once
#include "lvgl.h"

namespace board {

// Hooks into the display and the touch screen. Call once, after bsp_display_start(), with the display locked.
void display_turn_start(lv_display_t* display);

// Follows the accelerometer and glides the picture round. Call often (each main loop), with the display locked.
void display_turn_update();

// Off: the picture glides back upright and stays there. On by default.
void display_turn_set_on(bool on);
// For measuring the drawing at an angle: the picture glides to it and stays, whatever way the board is held,
// until display_turn_set_on() is called.
void display_turn_hold(float degrees);
bool display_turn_on();
float display_turn_angle(); // degrees, what the panel shows now

// While the panel is off there is nothing to turn: the picture catches up once it lights again.
void display_turn_set_paused(bool paused);

} // namespace board
