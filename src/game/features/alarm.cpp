// Alarm clock: rings on the chosen weekdays until you stroke the cat awake,
// snooze it, or it gives up after balance::kAlarmRingMaxMin minutes.
//
// The alarm uses calendar days (midnight to midnight), not game days (04:00 to 04:00),
// so that an alarm at 02:00 rings on the weekday you expect.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

static int calendar_day(Time t) {
  return (int)(t >= 0 ? t / kDay : -((-t + kDay - 1) / kDay));
}

void Game::alarm_dismiss(Time) {
  if (!state.alarm.ringing && state.alarm.snooze_until == 0) return;
  state.alarm.ringing = false;
  state.alarm.snooze_until = 0;
  emit(EventType::AlarmStopped);
}

void Game::alarm_snooze(Time now) {
  if (!state.alarm.ringing) return;
  state.alarm.ringing = false;
  state.alarm.snooze_until = now + balance::kSnoozeMinutes * kMinute;
  needs_save = true;
}

void Game::set_alarm(bool enabled, int minute) {
  minute = std::clamp(minute, 0, 24 * 60 - 1);
  if (minute != state.alarm.minute) state.alarm.last_fired_day = -1; // a new time may ring today
  state.alarm.enabled = enabled;
  state.alarm.minute = minute;
  needs_save = true;
}

void Game::set_alarm_days(uint8_t mask) {
  state.alarm.days_mask = mask & 0x7F; // 7 bits, one per weekday
  needs_save = true;
}

bool Game::alarm_near(Time now, Time lead) const {
  const Alarm& alarm = state.alarm;
  if (alarm.ringing || alarm.snooze_until != 0) return true;
  if (!alarm.enabled) return false;
  int today = calendar_day(now);
  for (int day = today; day <= today + 1; day++) { // an alarm just after midnight is near late in the evening
    if (day == alarm.last_fired_day || !bit_is_set(alarm.days_mask, weekday_of_day(day))) continue;
    Time rings = (Time)day * kDay + (Time)alarm.minute * kMinute;
    if (now >= rings - lead && now < rings + balance::kAlarmRingMaxMin * kMinute) return true;
  }
  return false;
}

// Once a second: start ringing, come back from a snooze, or give up ringing.
void Game::tick_alarm(Time now) {
  Alarm& alarm = state.alarm;
  int today = calendar_day(now);
  int minute = minute_of_day(now);

  bool rings_today = bit_is_set(alarm.days_mask, weekday_of_day(today));
  bool in_ring_window = minute >= alarm.minute && minute < alarm.minute + balance::kAlarmRingMaxMin;
  if (alarm.enabled && !alarm.ringing && alarm.last_fired_day != today && rings_today && in_ring_window) {
    alarm.ringing = true;
    alarm.rang_at = now;
    alarm.last_fired_day = today;
    emit(EventType::AlarmRinging);
  }

  if (alarm.snooze_until != 0 && now >= alarm.snooze_until) {
    alarm.snooze_until = 0;
    alarm.ringing = true;
    alarm.rang_at = now;
    emit(EventType::AlarmRinging);
  }

  if (alarm.ringing && now - alarm.rang_at >= balance::kAlarmRingMaxMin * kMinute) {
    alarm.ringing = false;
    emit(EventType::AlarmStopped);
  }
}

} // namespace pet
