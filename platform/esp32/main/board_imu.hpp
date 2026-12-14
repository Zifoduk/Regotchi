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

// Prints the readings to the console about 5 times a second, for tuning the thresholds.
void imu_set_debug(bool on);
bool imu_debug();

}  // namespace board
