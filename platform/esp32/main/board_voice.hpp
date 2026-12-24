// Speech to text: records the microphone and sends the recording to a speech server over Wi-Fi (a Whisper server
// that speaks OpenAI's transcription API, such as Speaches). Which server, its key and the model are set on the
// console and kept in flash (NVS), not in the firmware: the firmware is public.
#pragma once
#include <string>

#include "hal/hal.hpp"

namespace board {

void voice_init(); // reads the settings

// What hal::Platform's speech_... functions do on the board (see hal.hpp).
std::string voice_problem();
void voice_begin();
void voice_end();
void voice_cancel();
hal::SpeechStatus voice_status();

// The `voice` console command: what follows the word, e.g. "server https://...". Never prints the key.
void voice_command(const std::string& text);

} // namespace board
