#include "board_voice.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>

#include "board_wifi.hpp"
#include "bsp/esp-bsp.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/audio_mixer.hpp"
#include "hal/voice_request.hpp"
#include "nvs.h"

namespace board {
namespace {

const char* const TAG = "voice";
const char* const kNvsNamespace = "voice";
// Quick on a small home server (about 6 s; small.en took 22 s there and hears a little better).
const char* const kDefaultModel = "Systran/faster-whisper-base.en";
constexpr int kMaxSeconds = 10;           // a task is a short sentence; 10 s takes 312 KB of PSRAM
constexpr int kTestSeconds = 4;           // `voice test`
constexpr int kMinMs = 400;               // shorter is a tap, not speech
constexpr int kSettleMs = 60;             // dropped at the start: the microphone chip clicks as it powers up
constexpr float kMicGainDb = 30.0f;       // for someone speaking at arm's length
constexpr int kServerTimeoutMs = 45000;   // the first request also loads the model
constexpr size_t kReplyMaxBytes = 8192;   // the words of 10 s are a few hundred bytes
constexpr int kMaxJobs = 2;               // recordings under way, counting ones no longer wanted
constexpr size_t kChunk = 256;            // samples read at a time, about 12 ms
constexpr uint32_t kRecorderStack = 4096; // internal RAM, only while recording

struct Settings {
  std::string server; // "" = not set up
  std::string key;
  std::string model;
};

// One recording, from the button to its words. Shared by the console or screen, the recorder and the network job.
struct Recording {
  int16_t* samples = nullptr; // in PSRAM
  size_t room = 0, count = 0;
  int peak = 0;                  // the loudest sample, 0..32767
  std::atomic<bool> stop{false}; // the button was let go
  bool print = false;            // `voice test`: print the words
  ~Recording() { heap_caps_free(samples); }
};
using RecordingPtr = std::shared_ptr<Recording>;

// Shared between tasks: only touch them with s_mutex locked.
std::mutex s_mutex;
Settings s_settings;
hal::SpeechStatus s_status;
RecordingPtr s_current; // the one whose words are wanted

std::atomic<int> s_jobs{0};
std::atomic<bool> s_mic_busy{false};
esp_codec_dev_handle_t s_mic = nullptr; // made at the first recording; only the recorder task uses it

std::string read_setting(nvs_handle_t handle, const char* key) {
  size_t length = 0;
  if (nvs_get_str(handle, key, nullptr, &length) != ESP_OK || length <= 1) return "";
  std::string text(length, '\0');
  if (nvs_get_str(handle, key, text.data(), &length) != ESP_OK) return "";
  text.resize(length - 1); // drop the '\0' NVS stores at the end
  return text;
}

bool write_setting(const char* key, const std::string& value) {
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;
  bool ok = nvs_set_str(handle, key, value.c_str()) == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
}

// Sets how recording got on, unless it was cancelled or a newer one has taken over.
void set_status(const RecordingPtr& recording, hal::SpeechState state, const std::string& text = "") {
  if (recording->print && state == hal::SpeechState::Heard) std::printf("[voice] heard \"%s\"\n", text.c_str());
  if (recording->print && state == hal::SpeechState::Failed) std::printf("[voice] failed: %s\n", text.c_str());
  std::lock_guard<std::mutex> lock(s_mutex);
  if (s_current == recording) s_status = {state, text};
}

bool wanted(const RecordingPtr& recording) {
  std::lock_guard<std::mutex> lock(s_mutex);
  return s_current == recording;
}

// The network job: sends the recording and waits for its words.
void send(const RecordingPtr& recording) {
  Settings settings;
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    settings = s_settings;
  }
  std::string start = hal::speech_form_start(settings.model) + hal::wav_header(recording->count);
  std::string end = hal::speech_form_end();
  HttpPost post;
  post.url = settings.server + hal::kSpeechPath;
  post.content_type = std::string("multipart/form-data; boundary=") + hal::kSpeechBoundary;
  post.bearer = settings.key;
  post.body = {
      {start.data(), start.size()}, {recording->samples, recording->count * sizeof(int16_t)}, {end.data(), end.size()}};
  post.timeout_ms = kServerTimeoutMs;
  post.reply_max = kReplyMaxBytes;

  std::string reply, why, text;
  int64_t began = esp_timer_get_time();
  int status = wifi_http_post(post, reply, why);
  int ms = (int)((esp_timer_get_time() - began) / 1000);
  // The words themselves are not logged, only by `voice test`.
  ESP_LOGI(TAG, "%.1f s recorded, peak %d%%: the server said %d after %d ms %s",
           recording->count / (float)hal::kSpeechRate, recording->peak * 100 / 32767, status, ms, why.c_str());
  if (status == 200 && hal::speech_text(reply, text)) {
    set_status(recording, hal::SpeechState::Heard, text);
    return;
  }
  if (status > 0) ESP_LOGW(TAG, "the server's answer: %.200s", reply.c_str());
  if (status == 401 || status == 403)
    set_status(recording, hal::SpeechState::Failed, "The voice server refused the key");
  else if (status > 0)
    set_status(recording, hal::SpeechState::Failed, "The voice server had a problem");
  else
    set_status(recording, hal::SpeechState::Failed, "Can't reach the voice server");
}

// Records until the button is let go or there is no more room. False if the microphone doesn't work.
bool record(Recording& recording) {
  if (!s_mic) s_mic = bsp_audio_codec_microphone_init();
  if (!s_mic) return false;
  // The speaker and the microphone share one clock, so it records at the speaker's rate.
  esp_codec_dev_sample_info_t format = {};
  format.bits_per_sample = 16;
  format.channel = 1;
  format.sample_rate = hal::kAudioRate;
  if (esp_codec_dev_open(s_mic, &format) != ESP_CODEC_DEV_OK) return false;
  esp_codec_dev_set_in_gain(s_mic, kMicGainDb);

  hal::Downsampler downsampler(hal::kAudioRate, hal::kSpeechRate);
  int16_t chunk[kChunk];
  int settle = hal::kAudioRate * kSettleMs / 1000;
  bool ok = true;
  while (ok && !recording.stop && recording.count < recording.room) {
    ok = esp_codec_dev_read(s_mic, chunk, sizeof chunk) == ESP_CODEC_DEV_OK;
    if (settle > 0) {
      settle -= (int)kChunk;
      continue;
    }
    if (!ok) break;
    for (int16_t sample : chunk) recording.peak = std::max(recording.peak, std::min(std::abs((int)sample), 32767));
    recording.count +=
        downsampler.run(chunk, kChunk, recording.samples + recording.count, recording.room - recording.count);
  }
  esp_codec_dev_close(s_mic); // also powers the microphone down
  return ok;
}

// What the recorder task does. On its own, so everything in it is let go before the task ends.
void record_and_send(const RecordingPtr& recording) {
  bool ok = record(*recording);
  s_mic_busy = false;
  if (!wanted(recording)) return;
  if (!ok) {
    ESP_LOGE(TAG, "the microphone doesn't answer");
    set_status(recording, hal::SpeechState::Failed, "The microphone isn't working");
    return;
  }
  if (recording->count < (size_t)hal::kSpeechRate * kMinMs / 1000) {
    set_status(recording, hal::SpeechState::Failed, "Hold the button while you speak");
    return;
  }
  set_status(recording, hal::SpeechState::Working);
  s_jobs++;
  bool started = network_run_job([recording] {
    send(recording);
    s_jobs--;
  });
  if (started) return;
  s_jobs--;
  set_status(recording, hal::SpeechState::Failed, "Too busy to listen - try again");
}

void recorder_task(void* arg) {
  {
    std::unique_ptr<RecordingPtr> recording((RecordingPtr*)arg);
    record_and_send(*recording);
  }
  vTaskDelete(nullptr);
}

void begin(int seconds, bool print) {
  if (!voice_problem().empty()) return;
  auto recording = std::make_shared<Recording>();
  recording->print = print;
  recording->room = (size_t)hal::kSpeechRate * seconds;
  recording->samples = (int16_t*)heap_caps_malloc(recording->room * sizeof(int16_t), MALLOC_CAP_SPIRAM);
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_current = recording;
    s_status = {hal::SpeechState::Recording, ""};
  }
  s_mic_busy = true;
  auto* arg = new RecordingPtr(recording);
  if (recording->samples && xTaskCreate(recorder_task, "recorder", kRecorderStack, arg, 5, nullptr) == pdPASS) return;
  delete arg;
  s_mic_busy = false;
  ESP_LOGE(TAG, "no memory to record");
  set_status(recording, hal::SpeechState::Failed, "Too busy to listen - try again");
}

} // namespace

void voice_init() {
  Settings settings;
  nvs_handle_t handle;
  if (nvs_open(kNvsNamespace, NVS_READONLY, &handle) == ESP_OK) {
    settings = {read_setting(handle, "server"), read_setting(handle, "key"), read_setting(handle, "model")};
    nvs_close(handle);
  }
  if (settings.model.empty()) settings.model = kDefaultModel;
  std::lock_guard<std::mutex> lock(s_mutex);
  s_settings = settings;
}

std::string voice_problem() {
  {
    std::lock_guard<std::mutex> lock(s_mutex);
    if (s_settings.server.empty()) return "Voice isn't set up - tap Type";
  }
  if (!wifi_status().connected) return "No Wi-Fi - tap Type instead";
  if (s_mic_busy || s_jobs >= kMaxJobs) return "Still busy - try again in a moment";
  return "";
}

void voice_begin() {
  begin(kMaxSeconds, false);
}

void voice_end() {
  std::lock_guard<std::mutex> lock(s_mutex);
  if (!s_current) return;
  s_current->stop = true;
  if (s_status.state == hal::SpeechState::Recording) s_status.state = hal::SpeechState::Working;
}

void voice_cancel() {
  std::lock_guard<std::mutex> lock(s_mutex);
  if (s_current) s_current->stop = true;
  s_current = nullptr;
  s_status = {};
}

hal::SpeechStatus voice_status() {
  std::lock_guard<std::mutex> lock(s_mutex);
  return s_status;
}

void voice_command(const std::string& text) {
  size_t space = text.find(' ');
  std::string what = text.substr(0, space);
  std::string value = space == std::string::npos ? "" : text.substr(space + 1);
  if (what == "test") {
    std::string problem = voice_problem();
    if (!problem.empty()) return (void)std::printf("[voice] %s\n", problem.c_str());
    std::printf("[voice] recording for %d s: speak now\n", kTestSeconds);
    begin(kTestSeconds, true);
    return;
  }
  if (!value.empty() && (what == "server" || what == "key" || what == "model")) {
    if (value == "none") value = "";
    while (what == "server" && !value.empty() && value.back() == '/') value.pop_back();
    if (!write_setting(what.c_str(), value)) std::printf("[voice] couldn't save that\n");
    voice_init();
  } else if (!what.empty()) {
    std::printf("[voice] voice [server URL|key KEY|model NAME|test], or none in place of a value to clear it\n");
  }
  std::lock_guard<std::mutex> lock(s_mutex);
  std::printf("[voice] server %s, key %s, model %s\n", s_settings.server.empty() ? "none" : s_settings.server.c_str(),
              s_settings.key.empty() ? "none" : "set", s_settings.model.c_str());
}

} // namespace board
