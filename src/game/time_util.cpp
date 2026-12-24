#include "game/time_util.hpp"

#include "game/balance.hpp"

namespace pet {

// Division that rounds down, also for negative numbers (plain / rounds towards zero).
static Time floor_div(Time a, Time b) {
  return (a >= 0) ? a / b : -((-a + b - 1) / b);
}

int day_of(Time t) {
  return (int)floor_div(t - balance::kDayStartHour * kHour, kDay);
}

int minute_of_day(Time t) {
  return (int)((t - floor_div(t, kDay) * kDay) / kMinute);
}

int day_minute(Time t) {
  return (int)((t - day_start(day_of(t))) / kMinute) + balance::kDayStartHour * 60;
}

// 1970-01-01 was a Thursday (weekday 3 with Monday = 0).
int weekday_of_day(int day) {
  return (int)(((day + 3) % 7 + 7) % 7);
}

int week_of_day(int day) {
  return (int)floor_div(day + 3, 7);
}

Time day_start(int day) {
  return (Time)day * kDay + balance::kDayStartHour * kHour;
}

int wrap_minute(int minute) {
  const int kMinutesPerDay = 24 * 60;
  return ((minute % kMinutesPerDay) + kMinutesPerDay) % kMinutesPerDay;
}

// Converting between dates and day numbers. These are Howard Hinnant's well-known
// days_from_civil / civil_from_days algorithms: correct for every date, and you
// should never need to change them.
static int64_t days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

Time make_time(int year, int month, int day, int hour, int minute) {
  return days_from_civil(year, month, day) * kDay + hour * kHour + minute * kMinute;
}

void date_of(Time t, int& year, int& month, int& day) {
  int64_t z = floor_div(t, kDay) + 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  day = (int)(doy - (153 * mp + 2) / 5 + 1);
  month = (int)(mp < 10 ? mp + 3 : mp - 9);
  year = (int)(yoe + era * 400 + (month <= 2));
}

int month_of_day(int d) {
  int year = 0, month = 0, date = 0;
  date_of(day_start(d), year, month, date);
  return year * 12 + month - 1;
}

} // namespace pet
