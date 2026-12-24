// Time helpers. All game time is "local seconds": Unix seconds with the
// timezone offset already added, so day boundaries are simple division.
//
// Two kinds of day:
//   - a GAME day starts at 04:00 (balance::kDayStartHour), so staying up past midnight
//     still counts as the same day. Almost everything uses game days (day_of).
//   - a CALENDAR day starts at midnight. Only the clock face and the alarm use those.
// Days are numbered from 1 Jan 1970, so day numbers are large (around 20800 in 2026).
#pragma once
#include <cstdint>

namespace pet {

using Time = int64_t;

constexpr Time kMinute = 60;
constexpr Time kHour = 3600;
constexpr Time kDay = 86400;

int day_of(Time t);        // game day index (rolls over at balance::kDayStartHour)
int minute_of_day(Time t); // calendar minute 0..1439
// Minute within the game day on the clock face, carried past midnight:
// 04:00 -> 240 ... 23:59 -> 1439, 00:30 the next night -> 1470.
int day_minute(Time t);
int weekday_of_day(int day); // 0 = Monday ... 6 = Sunday
int week_of_day(int day);    // Monday-based week index
int wrap_minute(int minute); // any minute -> a time of day 0..1439 (-15 -> 23:45, 1500 -> 01:00)
Time day_start(int day);     // first second of a game day
Time make_time(int year, int month, int day, int hour, int minute); // local calendar -> Time
void date_of(Time t, int& year, int& month, int& day);              // calendar date
int month_of_day(int day); // year * 12 + month - 1 of a game day: changes on the 1st of each month

} // namespace pet
