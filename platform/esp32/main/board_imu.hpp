// QMI8658 accelerometer turned into the four hal::Motion gestures.
#pragma once
#include "hal/hal.hpp"

namespace board {

using MotionCallback = void (*)(hal::Motion m);

// Starts a background task that reads the IMU and calls cb (from that task) for each gesture.
void imu_start(MotionCallback cb);

// Records the face-down direction from the last second of readings (device flat, screen up,
// still) and keeps it in flash. Safe to call from any task.
hal::Calibration imu_calibrate();

// Records the angle the board is held at now (the last second, averaged) as upright, plus a quarter turn
// clockwise for the device's top (kDeviceTopDeg), and keeps it in flash.
// Safe to call from any task.
hal::Calibration imu_calibrate_upright();

// Turns what counts as straight by this many degrees clockwise: the picture is shown that much further clockwise
// from then on, at every angle. Kept in flash.
void imu_turn_upright(float degrees);

// Gravity across the screen, smoothed, in g, in panel coordinates (x right, y down): which way is down, for
// turning the picture (board_display_turn.cpp), with the upright calibration applied. Both 0 until the IMU has been
// read, or if there is none.
struct ScreenGravity {
  float x = 0, y = 0;
};
ScreenGravity imu_screen_gravity();

// Prints the readings to the console about 5 times a second, for tuning the thresholds.
void imu_set_debug(bool on);
bool imu_debug();

} // namespace board
