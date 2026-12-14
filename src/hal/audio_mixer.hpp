// Sample generator shared by the device and the simulator: queued square-wave
// tones mixed with at most one PCM clip. Not thread-safe: the platform calls it
// from one audio thread (or holds a lock around it).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace hal {

// Every clip and the speaker run at this rate: mono, signed 16-bit.
constexpr int kAudioRate = 22050;

class AudioMixer {
 public:
  // tone_amplitude: square-wave level (of 32767). Clips are scaled to the same
  // loudness, taking a typically mastered clip (RMS near 8192) as the reference.
  explicit AudioMixer(int tone_amplitude) : amp_(tone_amplitude) {}

  // Queue a tone after the ones waiting; frequency 0 is a rest. Dropped when the queue is full.
  void add_tone(int hz, int ms, int volume = 100) {
    if (ms <= 0 || count_ == kMaxTones) return;
    Tone& t = tones_[(head_ + count_++) % kMaxTones];
    t.hz = std::clamp(hz, 0, 20000);
    t.total = kAudioRate * std::min(ms, 5000) / 1000;
    t.pos = 0;
    t.volume = std::clamp(volume * volume / 100, 0, 100);
  }

  // Start a clip, replacing any clip that is playing. The samples must outlive playback.
  void play_clip(const int16_t* samples, size_t count, bool loop, int volume = 100) {
    clip_ = count ? samples : nullptr;
    clip_len_ = count;
    clip_pos_ = 0;
    loop_ = loop;
    clip_volume_ = std::clamp(volume * volume / 100, 0, 100);
  }

  void stop_clip() { clip_ = nullptr; }

  bool idle() const { return count_ == 0 && !clip_; }

  // Fill n samples; silence once nothing is left to play.
  void fill(int16_t* out, size_t n) {
    for (size_t i = 0; i < n; i++) {
      int32_t v = 0;
      if (count_) {
        Tone& t = tones_[head_];
        if (t.hz > 0) {
          bool high = (int64_t)t.pos * t.hz * 2 / kAudioRate % 2 == 0; // square wave: chiptune flavour
          int32_t fade = std::min(200, t.total - t.pos);               // no click at the end
          int32_t amp = amp_ * t.volume / 100;
          v += (high ? amp : -amp) * fade / 200;
        }
        if (++t.pos >= t.total) {
          head_ = (head_ + 1) % kMaxTones;
          count_--;
        }
      }
      if (clip_) {
        v += (int32_t)clip_[clip_pos_] * amp_ / 8192 * clip_volume_ / 100;
        if (++clip_pos_ >= clip_len_) {
          if (loop_)
            clip_pos_ = 0;
          else
            clip_ = nullptr;
        }
      }
      out[i] = (int16_t)std::clamp<int32_t>(v, -32768, 32767);
    }
  }

 private:
  static constexpr int kMaxTones = 32;
  struct Tone {
    int hz, total, pos, volume;
  };

  int amp_;
  Tone tones_[kMaxTones] = {};
  int head_ = 0, count_ = 0;
  const int16_t* clip_ = nullptr;
  size_t clip_len_ = 0, clip_pos_ = 0;
  bool loop_ = false;
  int clip_volume_ = 100;
};

} // namespace hal
