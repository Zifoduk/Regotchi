// Tones and sound clips on the ES8311 codec and speaker, played by a background task.
#pragma once
#include <cstddef>
#include <cstdint>

namespace board {

void audio_init();
void audio_tone(int freq_hz, int ms);  // queues; frequency 0 is a rest. Never blocks.
void audio_clip(const int16_t* samples, size_t count, bool loop);  // see hal::Platform::play_clip
void audio_clip_stop();
void audio_set_volume(int percent);

}  // namespace board
