#include "board_audio.hpp"

#include <algorithm>
#include <cstring>

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "hal/audio_mixer.hpp"

namespace board {
namespace {

const char* const TAG = "audio";
constexpr int kAmplitude = 24000; // of 32767; the codec volume scales it further
constexpr int kDefaultVolume = 100;
constexpr int kChunk = 256; // ~12 ms: how quickly a new sound or a stop is heard

// Requests from the UI to the audio task, which owns the mixer.
struct Cmd {
  enum Kind : uint8_t { Tone, Clip, Stop } kind;
  bool loop;
  int16_t hz, ms;
  const int16_t* samples;
  size_t count;
  uint8_t volume;
};

esp_codec_dev_handle_t s_speaker = nullptr;
QueueHandle_t s_queue = nullptr;

void apply(hal::AudioMixer& mix, const Cmd& c) {
  switch (c.kind) {
  case Cmd::Tone:
    mix.add_tone(c.hz, c.ms, c.volume);
    break;
  case Cmd::Clip:
    mix.play_clip(c.samples, c.count, c.loop, c.volume);
    break;
  case Cmd::Stop:
    mix.stop_clip();
    break;
  }
}

void audio_task(void*) {
  static hal::AudioMixer mix(kAmplitude);
  static int16_t buf[kChunk];
  bool flushed = true;
  for (;;) {
    // Sleep until there is something to play; while playing, pick up requests between chunks.
    TickType_t wait = mix.idle() && flushed ? portMAX_DELAY : 0;
    Cmd c;
    while (xQueueReceive(s_queue, &c, wait) == pdTRUE) {
      apply(mix, c);
      wait = 0;
    }
    if (mix.idle()) {
      // Push silence through the DMA buffers so the last sound is heard in full.
      std::memset(buf, 0, sizeof buf);
      for (int i = 0; i < 8; i++) esp_codec_dev_write(s_speaker, buf, sizeof buf);
      flushed = true;
      continue;
    }
    mix.fill(buf, kChunk);
    esp_codec_dev_write(s_speaker, buf, sizeof buf);
    flushed = false;
  }
}

void send(const Cmd& c) {
  if (s_queue) xQueueSend(s_queue, &c, 0); // a full queue drops the request rather than stall the UI
}

} // namespace

void audio_init() {
  s_speaker = bsp_audio_codec_speaker_init();
  if (!s_speaker) {
    ESP_LOGE(TAG, "speaker codec not found; sounds are off");
    return;
  }
  esp_codec_dev_sample_info_t fs = {};
  fs.bits_per_sample = 16;
  fs.channel = 1;
  fs.sample_rate = hal::kAudioRate;
  if (esp_codec_dev_open(s_speaker, &fs) != ESP_CODEC_DEV_OK) {
    ESP_LOGE(TAG, "could not open the speaker; sounds are off");
    s_speaker = nullptr;
    return;
  }
  esp_codec_dev_set_out_vol(s_speaker, kDefaultVolume);
  s_queue = xQueueCreate(32, sizeof(Cmd));
  xTaskCreate(audio_task, "audio", 4096, nullptr, 5, nullptr);
}

void audio_tone(int freq_hz, int ms, int volume) {
  if (ms <= 0) return;
  send({Cmd::Tone, false, (int16_t)std::clamp(freq_hz, 0, 20000), (int16_t)std::min(ms, 5000), nullptr, 0,
        (uint8_t)std::clamp(volume, 0, 100)});
}

void audio_clip(const int16_t* samples, size_t count, bool loop, int volume) {
  send({Cmd::Clip, loop, 0, 0, samples, count, (uint8_t)std::clamp(volume, 0, 100)});
}

void audio_clip_stop() {
  send({Cmd::Stop, false, 0, 0, nullptr, 0, 0});
}

void audio_set_volume(int percent) {
  if (s_speaker) esp_codec_dev_set_out_vol(s_speaker, std::clamp(percent, 0, 100));
}

} // namespace board
