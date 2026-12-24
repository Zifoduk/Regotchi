// Speech to text: what a recording needs to be sent to a speech server, and reading its answer. The server speaks
// OpenAI's transcription API (POST /v1/audio/transcriptions), as Speaches does. The board uses it
// (platform/esp32/main/board_voice.cpp); it is here, with no hardware in it, so tests/test_core.cpp can test it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace hal {

constexpr int kSpeechRate = 16000; // samples a second: what Whisper works in, so more would only be a longer upload
constexpr const char* kSpeechPath = "/v1/audio/transcriptions";
constexpr const char* kSpeechBoundary = "----pet-voice-boundary";

// Turns samples at one rate into fewer at another, piece by piece as they are recorded (straight lines between
// samples: plenty for speech).
class Downsampler {
 public:
  Downsampler(int from_rate, int to_rate) : from_(from_rate), to_(to_rate) {}

  // Writes at most room samples to out and returns how many it wrote.
  size_t run(const int16_t* in, size_t count, int16_t* out, size_t room) {
    size_t written = 0;
    for (size_t i = 0; i < count; i++) {
      // phase_ is where the next output sample lies between the last input sample (0) and this one (to_).
      while (phase_ < to_) {
        if (written == room) return written;
        out[written++] = (int16_t)(last_ + (int64_t)(in[i] - last_) * phase_ / to_);
        phase_ += from_;
      }
      phase_ -= to_;
      last_ = in[i];
    }
    return written;
  }

 private:
  int from_, to_;
  int phase_ = 0;
  int last_ = 0;
};

// The 44 bytes that make raw samples (mono, 16-bit, kSpeechRate) a WAV file.
inline std::string wav_header(size_t samples) {
  std::string header;
  auto number = [&header](uint32_t value, int bytes) {
    for (int i = 0; i < bytes; i++) header += (char)(value >> (8 * i) & 0xFF);
  };
  uint32_t bytes = (uint32_t)(samples * sizeof(int16_t));
  header += "RIFF";
  number(36 + bytes, 4);
  header += "WAVEfmt ";
  number(16, 4); // the size of this part
  number(1, 2);  // plain samples
  number(1, 2);  // mono
  number(kSpeechRate, 4);
  number(kSpeechRate * sizeof(int16_t), 4);
  number(sizeof(int16_t), 2);
  number(16, 2); // bits a sample
  header += "data";
  number(bytes, 4);
  return header;
}

// The upload is a form: the text before the recording's WAV file, and the text after it.
inline std::string speech_form_start(const std::string& model) {
  auto field = [](const std::string& name, const std::string& value) {
    return std::string("--") + kSpeechBoundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"\r\n\r\n" +
           value + "\r\n";
  };
  return field("model", model) + field("language", "en") + field("response_format", "json") + "--" + kSpeechBoundary +
         "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"task.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
}

inline std::string speech_form_end() {
  return std::string("\r\n--") + kSpeechBoundary + "--\r\n";
}

// The words in the server's answer, {"text":"Call mum"}, without spaces round them. False if there is no such text.
inline bool speech_text(const std::string& json, std::string& text) {
  size_t at = json.find("\"text\"");
  if (at == std::string::npos) return false;
  at = json.find_first_not_of(" \t\r\n", at + 6);
  if (at == std::string::npos || json[at] != ':') return false;
  at = json.find_first_not_of(" \t\r\n", at + 1);
  if (at == std::string::npos || json[at] != '"') return false;
  std::string result;
  for (at++; at < json.size() && json[at] != '"'; at++) {
    char c = json[at];
    if (c == '\\') {
      if (++at >= json.size()) return false;
      c = json[at];
      if (c == 'u') { // \u00e9: kept if the screen's fonts can show it (plain ASCII), otherwise left out
        if (at + 4 >= json.size()) return false;
        long code = std::strtol(json.substr(at + 1, 4).c_str(), nullptr, 16);
        at += 4;
        if (code == 0x2018 || code == 0x2019) code = '\'';
        if (code < 0x20 || code > 0x7E) continue;
        c = (char)code;
      } else if (c == 'n' || c == 't' || c == 'r' || c == 'b' || c == 'f') {
        c = ' ';
      }
    }
    if (c == '\n') c = ' '; // a task's title is one line of the save
    result += c;
  }
  if (at >= json.size()) return false; // cut short
  size_t first = result.find_first_not_of(' ');
  text = first == std::string::npos ? "" : result.substr(first, result.find_last_not_of(' ') - first + 1);
  return true;
}

} // namespace hal
