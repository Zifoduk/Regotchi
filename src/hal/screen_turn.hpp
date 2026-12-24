// Turning the picture so it stays upright whichever way the device is stood or held, to any angle.
// Shared by the simulator and the board, like audio_mixer.hpp.
//
// LVGL draws the screen the normal way up into a full-screen picture, as it always has. The platform then
// sends that picture to the panel turned by an angle, a band at a time (turn_band), and turns touches back
// the other way (turn_touch), so a tap lands on what is drawn under the finger. The UI knows nothing about
// it. The round screen suits this: the circle turns into itself, so nothing is ever cut off.
//
// TurnFollower picks the angle from the accelerometer and glides to it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hal {

// ---- Tuning
constexpr float kTurnFlatG = 0.5f;    // gravity across the screen below this (in g): lying flat, keep the angle
constexpr float kTurnDeadZoneDeg = 3; // tilts smaller than this from the current angle are ignored (hand shake)
constexpr float kTurnGlideMs = 120;   // how quickly the picture catches up (time constant)
constexpr float kTurnSnapDeg = 0.2f;  // closer than this, jump to the angle and stop moving
constexpr int kTurnScreen = 466;      // the panel is this many pixels square
// The case has 14 flat sides. The picture turns half a side at a time: 28 steps of about 12.9 degrees.
constexpr int kTurnCaseSides = 14;
constexpr float kTurnCaseSideDeg = 360.0f / kTurnCaseSides;
constexpr float kTurnCaseStepDeg = kTurnCaseSideDeg / 2;

// An area of the screen in pixels, x2 and y2 included (like lv_area_t). Empty when x2 < x1.
struct TurnArea {
  int x1 = 0, y1 = 0, x2 = -1, y2 = -1;
  bool empty() const { return x2 < x1 || y2 < y1; }
};

// The angle in degrees, from -180 to 180.
inline float turn_wrap(float degrees) {
  degrees = std::fmod(degrees + 180.0f, 360.0f);
  if (degrees < 0) degrees += 360.0f;
  return degrees - 180.0f;
}

// How far to turn the picture (degrees, clockwise on the panel) to keep it upright, given the direction of
// gravity across the screen in panel coordinates (x right, y down, in g). 0 when held the normal way up.
inline float upright_angle(float down_x, float down_y) {
  return std::atan2(-down_x, down_y) * 180.0f / 3.14159265f;
}

// Turns a gravity reading by the "upright" calibration (Settings > Set upright): degrees is what upright_angle()
// gave while the device was held the way its owner calls straight. Afterwards that position gives 0.
inline void turn_gravity(float& down_x, float& down_y, float degrees) {
  float radians = degrees * 3.14159265f / 180.0f;
  float c = std::cos(radians), s = std::sin(radians);
  float x = down_x * c + down_y * s, y = down_y * c - down_x * s;
  down_x = x;
  down_y = y;
}

// Follows the tilt: ignores small wobbles, keeps the angle while the device lies flat, and glides rather
// than jumps to a new angle. With step_deg set, it only stops on whole steps (counted from upright): it moves to
// another step once the tilt is more than half a step, plus the dead zone, away from the one it is on, so it
// doesn't flick back and forth on a corner of the case.
struct TurnFollower {
  float angle = 0;    // degrees, what to show now
  float target = 0;   // degrees, where it is heading
  float step_deg = 0; // 0: any angle; otherwise only whole steps (kTurnCaseStepDeg for the case)

  // A new reading of gravity across the screen (panel coordinates, in g).
  void tilt(float down_x, float down_y) {
    if (std::hypot(down_x, down_y) < kTurnFlatG) return; // flat: gravity says nothing about which way is up
    float measured = upright_angle(down_x, down_y);
    float away = std::fabs(turn_wrap(measured - target));
    if (step_deg <= 0) {
      if (away > kTurnDeadZoneDeg) target = measured;
    } else if (away > step_deg / 2 + kTurnDeadZoneDeg) {
      target = turn_wrap(std::round(measured / step_deg) * step_deg);
    }
  }

  // Move towards the target. True if the angle changed (the panel needs the whole picture again).
  bool advance(float elapsed_ms) {
    float gap = turn_wrap(target - angle); // the short way round
    if (gap == 0) return false;
    if (std::fabs(gap) < kTurnSnapDeg) {
      angle = target;
      return true;
    }
    float share = 1.0f - std::exp(-std::max(0.0f, elapsed_ms) / kTurnGlideMs);
    angle = turn_wrap(angle + gap * share);
    return share > 0;
  }
};

// Where a touch on the panel lands in the upright picture. A touch in the panel's corners (outside the circle,
// so never a real one) can land off the picture: it is kept on its edge.
inline void turn_touch(float angle_deg, int& x, int& y) {
  if (angle_deg == 0) return;
  float radians = angle_deg * 3.14159265f / 180.0f;
  float c = std::cos(radians), s = std::sin(radians);
  float centre = kTurnScreen / 2.0f;
  float dx = x + 0.5f - centre, dy = y + 0.5f - centre;
  x = std::clamp((int)std::floor(centre + c * dx + s * dy), 0, kTurnScreen - 1);
  y = std::clamp((int)std::floor(centre - s * dx + c * dy), 0, kTurnScreen - 1);
}

// Draws the panel area (x1..x2, y1..y2) of the picture turned by angle_deg into out (packed rows, x2 - x1 + 1
// wide). picture is the upright screen, kTurnScreen square. Each panel pixel takes the nearest picture pixel;
// anything that comes from outside the picture (the square's corners, never inside the circle) is black.
inline void turn_band(const uint16_t* picture, float angle_deg, int x1, int y1, int x2, int y2, uint16_t* out) {
  // Fixed point, 16 bits after the point: the same sums as turn_touch, stepped along each row.
  float radians = angle_deg * 3.14159265f / 180.0f;
  float c = std::cos(radians), s = std::sin(radians);
  float centre = kTurnScreen / 2.0f;
  const float one = 65536.0f;
  int32_t step_x = (int32_t)std::lround(c * one), step_y = (int32_t)std::lround(-s * one);
  // Upright or upside down (one of the case's steps), each panel row is one picture row, forwards or backwards:
  // copy it straight, with no sums per pixel. The pixels are the ones the sums below would pick.
  bool row_to_row = step_y == 0 && (step_x == 65536 || step_x == -65536);
  int width = x2 - x1 + 1;
  // Where the picture pixel for panel pixel x1 of row y is, 16 bits after the point.
  auto row_start = [&](int y, int32_t& sx, int32_t& sy) {
    float dx = x1 + 0.5f - centre, dy = y + 0.5f - centre;
    sx = (int32_t)std::lround((centre + c * dx + s * dy) * one);
    sy = (int32_t)std::lround((centre - s * dx + c * dy) * one);
  };
  // Row y of the band, stepping through the picture from the row's start.
  auto draw_row = [&](int y, uint16_t* row) {
    int32_t sx, sy;
    row_start(y, sx, sy);
    for (int x = x1; x <= x2; x++) {
      int32_t px = sx >> 16, py = sy >> 16; // floor, also for negative values
      bool inside = (uint32_t)px < (uint32_t)kTurnScreen && (uint32_t)py < (uint32_t)kTurnScreen;
      *row++ = inside ? picture[py * kTurnScreen + px] : 0;
      sx += step_x;
      sy += step_y;
    }
  };

  if (row_to_row) {
    for (int y = y1; y <= y2; y++, out += width) {
      int32_t sx, sy;
      row_start(y, sx, sy);
      int py = sy >> 16, first = sx >> 16, last = first + (step_x > 0 ? width - 1 : 1 - width);
      if ((uint32_t)py >= (uint32_t)kTurnScreen || std::min(first, last) < 0 || std::max(first, last) >= kTurnScreen) {
        draw_row(y, out);
        continue;
      }
      const uint16_t* from = picture + py * kTurnScreen + first;
      if (step_x > 0)
        std::copy(from, from + width, out);
      else
        for (int i = 0; i < width; i++) out[i] = from[-i];
    }
    return;
  }
  for (int y = y1; y <= y2; y++, out += width) draw_row(y, out);
}

// Grows an area to even edges: the panel only takes areas that start on an even pixel and are an even
// number of pixels wide and tall.
inline TurnArea turn_even(TurnArea area) {
  area.x1 &= ~1;
  area.y1 &= ~1;
  area.x2 |= 1;
  area.y2 |= 1;
  return area;
}

// The part of the panel that changes when area of the upright picture changes, shown turned by angle_deg:
// the box round the turned area, one pixel bigger for rounding, kept on the screen, with even edges.
inline TurnArea turned_bounds(const TurnArea& area, float angle_deg) {
  if (area.empty()) return area;
  float radians = angle_deg * 3.14159265f / 180.0f;
  float c = std::cos(radians), s = std::sin(radians);
  float centre = kTurnScreen / 2.0f;
  float corners[4][2] = {{(float)area.x1, (float)area.y1},
                         {(float)area.x2 + 1, (float)area.y1},
                         {(float)area.x1, (float)area.y2 + 1},
                         {(float)area.x2 + 1, (float)area.y2 + 1}};
  float low_x = 1e9f, low_y = 1e9f, high_x = -1e9f, high_y = -1e9f;
  for (const auto& corner : corners) {
    // Picture to panel: turn by +angle round the centre (the opposite of turn_touch).
    float dx = corner[0] - centre, dy = corner[1] - centre;
    float x = centre + c * dx - s * dy, y = centre + s * dx + c * dy;
    low_x = std::min(low_x, x);
    low_y = std::min(low_y, y);
    high_x = std::max(high_x, x);
    high_y = std::max(high_y, y);
  }
  TurnArea out;
  out.x1 = std::max(0, (int)std::floor(low_x) - 1);
  out.y1 = std::max(0, (int)std::floor(low_y) - 1);
  out.x2 = std::min(kTurnScreen - 1, (int)std::ceil(high_x) + 1);
  out.y2 = std::min(kTurnScreen - 1, (int)std::ceil(high_y) + 1);
  return turn_even(out);
}

// The columns of rows y1..y2 that are inside the round screen (with even edges). The panel's corners can't be
// seen, so there is no need to send them.
inline void turn_circle_span(int y1, int y2, int& x1, int& x2) {
  float centre = kTurnScreen / 2.0f;
  // The widest row of the band is the one nearest the middle.
  float nearest = std::clamp(centre, (float)y1, (float)y2 + 1) - centre;
  float half = std::sqrt(std::max(0.0f, centre * centre - nearest * nearest));
  x1 = std::max(0, (int)std::floor(centre - half) - 1) & ~1;
  x2 = std::min(kTurnScreen - 1, (int)std::ceil(centre + half) + 1) | 1;
}

} // namespace hal
