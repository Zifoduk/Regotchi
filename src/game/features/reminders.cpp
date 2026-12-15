// Reminders: quiet hours, and which reminders the user has let slide.
//
// Each feature sends its own reminder from its tick (tick_water, tick_vitamins, tick_weigh_in_reminder,
// tick_activity_reminder, tick_tasks). None of them goes off during quiet hours (22:00 -> 09:00): a reminder
// set for 08:00 waits until 09:00. A reminder left undone for a while counts as "ignored": the cat shows a
// sad face for it (see mood() in cat.cpp) and the Home page flashes its button.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

bool Game::quiet_hours(Time now) const {
  int minute = day_minute(now); // 04:00 .. 03:59 the next night, as 240 .. 1679
  return minute >= balance::kQuietStartMin || minute < balance::kQuietEndMin;
}

int Game::reminder_minute(int minute) {
  return std::max(minute, balance::kQuietEndMin);
}

Ignored Game::ignored(Time now) const {
  Ignored result;
  if (quiet_hours(now)) return result;
  int minute = day_minute(now);
  const DayLog& today = day(day_of(now));

  // Water: this hour's reminder went off and no glass has been drunk since the hour began.
  int hour_start = minute / 60 * 60;
  bool water_reminded = bit_is_set(today.water_reminded, minute / 60);
  bool drank_this_hour = !today.glass_minutes.empty() && today.glass_minutes.back() >= hour_start;
  result.water = water_reminded && today.glasses() < state.water_goal && !drank_this_hour &&
                 minute >= hour_start + balance::kWaterIgnoredMin;

  for (int i = 0; i < (int)state.vitamins.size(); i++) {
    bool late = minute >= reminder_minute(state.vitamins[i].minute) + balance::kVitaminIgnoredMin;
    if (bit_is_set(today.vit_reminded, i) && !today.took_vitamin(i) && late) result.vitamin = true;
  }

  result.weigh_in = today.weigh_reminded && !today.weighed &&
                    minute >= reminder_minute(state.weigh_in_minute) + balance::kWeighInIgnoredMin;

  result.activity = today.activity_reminded && !state.activity.active &&
                    active_minutes_today(now) < state.activity_goal &&
                    minute >= reminder_minute(state.activity_minute) + balance::kActivityIgnoredMin;
  return result;
}

} // namespace pet
