// Time helpers. All game time is "local seconds": Unix seconds with the
// timezone offset already added, so day boundaries are simple division.
#pragma once
#include <cstdint>

namespace pet {

using Time = int64_t;

constexpr Time kMinute = 60;
constexpr Time kHour = 3600;
constexpr Time kDay = 86400;

int day_of(Time t);            // game day index (rolls over at balance::kDayStartHour)
int minute_of_day(Time t);     // calendar minute 0..1439
// Minute within the game day on the clock face, carried past midnight:
// 04:00 -> 240 ... 23:59 -> 1439, 00:30 the next night -> 1470.
int day_minute(Time t);
int weekday_of_day(int day);   // 0 = Monday ... 6 = Sunday
int week_of_day(int day);      // Monday-based week index
Time day_start(int day);       // first second of a game day
Time make_time(int year, int month, int day, int hour, int minute);  // local calendar -> Time
void date_of(Time t, int& year, int& month, int& day);                // calendar date

}  // namespace pet
