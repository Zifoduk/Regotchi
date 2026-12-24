// Sound effects. Each has a name and a short tune of beeps.
//
// To use a real recording instead of beeps, put a WAV file named after the sound in
// src/audio/ (for example src/audio/drink.wav). It is converted at build time by
// tools/wav2c.py and plays instead of the beeps. Only one recording plays at a time.
#include <cstring>

#include "ui/assets.hpp" // the clips: built in (tools/wav2c.py) or from the memory card
#include "ui/ui.hpp"

namespace ui {

struct Note {
  int hz; // pitch; 0 is a rest
  int ms; // length
};

struct SoundEffect {
  const char* name;
  pet::SoundGroup group;
  Note notes[6]; // up to six notes; unused ones stay {0, 0}
};

static const SoundEffect kSounds[] = {
    {"alarm", pet::kSoundAlarm, {{988, 150}, {0, 100}, {988, 150}}},
    {"tap", pet::kSoundTouch, {{1200, 25}}},
    {"drink", pet::kSoundMisc, {{900, 40}, {1300, 50}}},
    {"pill", pet::kSoundMisc, {{1000, 60}, {1500, 60}}},
    {"reward", pet::kSoundMisc, {{660, 70}, {880, 70}, {1320, 120}}},
    {"fanfare", pet::kSoundMisc, {{523, 90}, {659, 90}, {784, 90}, {1046, 220}}},
    // Each big moment has its own tune (see celebration.cpp).
    {"quest", pet::kSoundMisc, {{784, 60}, {1046, 60}, {1318, 120}}},
    {"levelup", pet::kSoundMisc, {{523, 70}, {659, 70}, {784, 70}, {1046, 70}, {1318, 70}, {1568, 260}}},
    {"perfect", pet::kSoundMisc, {{1046, 90}, {0, 30}, {1046, 90}, {1318, 90}, {1568, 90}, {2093, 320}}},
    {"knockout", pet::kSoundMisc, {{196, 70}, {131, 70}, {98, 180}, {0, 260}, {784, 90}, {1046, 260}}},
    {"remind", pet::kSoundMisc, {{880, 120}, {0, 80}, {880, 120}}},
    // The notification chime for reminders: its own tune and its own volume (Settings > Reminders).
    {"notify", pet::kSoundReminder, {{1319, 90}, {0, 40}, {1568, 90}, {0, 40}, {2093, 180}}},
    {"sad", pet::kSoundMisc, {{440, 120}, {330, 220}}},
    {"purr", pet::kSoundMisc, {{140, 60}, {0, 30}, {140, 60}}},
    {"start", pet::kSoundMisc, {{660, 60}, {990, 90}}},
};

static const SoundEffect* find_sound(const char* name) {
  for (const SoundEffect& effect : kSounds)
    if (std::strcmp(effect.name, name) == 0) return &effect;
  return nullptr;
}

static int s_alarm_clip_volume = 0; // volume of the looping alarm recording; 0 = not playing
static int volume_for(pet::SoundGroup group) {
  const pet::Settings& settings = game().state.settings;
  return settings.sound ? settings.volume[group] : 0;
}

// Play a sound at its group's volume, whatever the time.
static void play(const char* name) {
  const SoundEffect* effect = find_sound(name);
  int volume = volume_for(effect ? effect->group : pet::kSoundMisc);
  if (volume == 0) return;

  const int16_t* samples;
  uint32_t count;
  if (assets::find_clip(name, samples, count) && s_alarm_clip_volume == 0) { // while the alarm loops: beeps
    hw().play_clip(samples, count, false, volume);
    return;
  }
  if (!effect) return;
  for (const Note& note : effect->notes) {
    if (note.ms == 0) break; // end of the tune
    hw().tone(note.hz, note.ms, volume);
  }
}

void sound(const char* name) {
  const SoundEffect* effect = find_sound(name);
  bool alarm = effect && effect->group == pet::kSoundAlarm;
  if (!alarm && game().quiet_hours(now())) return; // quiet hours: only the alarm sounds
  play(name);
}

// A short sample at the current volume, for the Settings page. It plays in quiet hours too: you asked for it.
void preview_sound(pet::SoundGroup group) {
  if (group == pet::kSoundTouch) play("tap");
  if (group == pet::kSoundMisc) play("drink");
  if (group == pet::kSoundReminder) play("notify");
  if (group == pet::kSoundAlarm && !game().state.alarm.ringing) {
    play("alarm");
    lv_timer_t* timer = lv_timer_create(
        [](lv_timer_t*) {
          if (s_alarm_clip_volume == 0) hw().stop_clip();
        },
        1500, nullptr);
    lv_timer_set_repeat_count(timer, 1); // run once
  }
}

// ------------------------------------------------------------ the alarm
// The alarm sounds for as long as it rings. A recording (src/audio/alarm.wav) loops and
// stops the moment the alarm is dismissed, snoozed or muted. Without one, the beeps
// repeat every 1.2 seconds.

static void alarm_sound(bool beep_now) {
  int volume = game().state.alarm.ringing ? volume_for(pet::kSoundAlarm) : 0;
  const int16_t* samples;
  uint32_t count;
  if (assets::find_clip("alarm", samples, count)) {
    if (volume != s_alarm_clip_volume) {
      if (volume > 0)
        hw().play_clip(samples, count, true, volume);
      else
        hw().stop_clip();
      s_alarm_clip_volume = volume;
    }
  } else if (volume > 0 && beep_now) {
    sound("alarm");
  }
}

void update_alarm_sound() {
  alarm_sound(false);
}

void sound_init() {
  lv_timer_create([](lv_timer_t*) { alarm_sound(true); }, 1200, nullptr);
}

} // namespace ui
