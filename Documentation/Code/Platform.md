# Devices, builds and tests

## `hal::Platform`: what a device must provide

[src/hal/hal.hpp](../../src/hal/hal.hpp) lists everything the app needs from a device, as a
class with *virtual* functions (functions each device fills in its own way):

| Function | Simulator | Board |
| :--- | :--- | :--- |
| `local_time()` | a game clock you can speed up and skip | the RTC chip (PCF85063), corrected from the internet when on Wi-Fi |
| `set_brightness(level)` | darkens the window | the AMOLED panel |
| `tone(hz, ms)`, `play_clip(...)` | your speakers (SDL audio) | the ES8311 speaker |
| `load(text)` / `save(text)` | `sim_save.txt` | flash (NVS) |
| `speech_begin()` / `speech_end(text)` | canned phrases | not yet (no speech-to-text) |
| `calibrate_motion()` | nothing | records which way is "face up" |
| `wifi_...()` (scan, join, forget, status) | made-up networks; any password connects | Wi-Fi (`board_wifi.*`); remembered networks are kept in flash |

The display and touch screen aren't in this list: each platform connects them to LVGL directly.
Motion gestures (shake, desk tap, face down, pick up) come in the other direction: the platform
calls `app_on_motion(...)`.

[audio_mixer.hpp](../../src/hal/audio_mixer.hpp) turns queued beeps and sound clips into audio
samples. Both platforms use it.

## `src/app.cpp`: the glue

Each platform's `main` sets up the screen and touch, then calls:

- `app_init(platform)`: loads the save (or starts a new game), builds the UI with `ui::init`, and
  starts a once-a-second timer that runs `game.tick()` and `ui::update()`.
- `app_loop()`, over and over (the simulator): runs LVGL (drawing, touches, animations, timers), sets the brightness
  (dim after 20 s, off after 10 min at night or when face down, back home after 60 s; see "Screen" in
  Decisions.md), tells the UI which of those the screen is in (`ui::set_screen`) and saves 2 s after any change.
- `app_update()` instead, on the board: the same minus running LVGL, because the board package's own LVGL
  task does that. Running LVGL from two tasks made the low-priority main loop draw frames, slowly.
- `app_on_motion(gesture)` when the motion sensor sees a gesture.

## The simulator (`platform/sim/main_sim.cpp`)

An SDL2 window that behaves like the round screen. The mouse is your finger. The keyboard
shortcuts (shake, skip time, speed up...) are listed in the main [README](../../README.md). It
saves the game to `sim_save.txt`. Under hot reload (`tools/sim_watch.py`) it also keeps the game
clock, speed and window position across restarts, so you pick up where you were.

`--headless --script "..."` runs without a window, for screenshots and quick checks.

## The board (`platform/esp32/`)

An ESP-IDF project for the Waveshare ESP32-S3-Touch-AMOLED-1.75. Waveshare's board package starts
the panel, touch and an LVGL task.

| File | Does |
| :--- | :--- |
| `main/main_esp32.cpp` | `app_main`: start-up, the `hal::Platform` for the board, the USB serial console |
| `main/board_clock.*` | the RTC clock |
| `main/board_wifi.*` | Wi-Fi (remembered networks in NVS, tried in turn by a background task, which also runs the scans for the Wi-Fi screen) and internet time (SNTP), which sets the RTC from the main loop |
| `main/board_lvgl_memory.cpp` | puts LVGL's memory in PSRAM, so internal RAM stays free for the display (it needs a ~46 KB block for every frame) and Wi-Fi. For the same reason LVGL's code runs from flash, not internal RAM (`LV_ATTRIBUTE_FAST_MEM_USE_IRAM` off). Check with the `mem` console command |
| `main/board_audio.*` | the speaker, on a background task |
| `main/board_imu.*` | the motion sensor (QMI8658), turned into the four gestures |
| `main/CMakeLists.txt` | which files to build; it builds the same `src/` as the simulator |

`tools/esp32.sh flash` builds, flashes, sets the board's clock and opens the serial monitor. The
console commands are in the main README.

LVGL runs on its own task on the board. `main_esp32.cpp` locks LVGL before calling into the app,
so the app code never needs to worry about this.

## The build

[CMakeLists.txt](../../CMakeLists.txt) (desktop) builds four things:

| Target | From | Is |
| :--- | :--- | :--- |
| `pet_core` | `src/game/**` | the game rules (no LVGL) |
| `core_tests` | `tests/test_core.cpp` + `pet_core` | the unit tests |
| `pet_app` | `src/app.cpp`, `src/ui/**` | the app and UI (needs LVGL, sprites, sounds) |
| `tamagotchi_sim` | `platform/sim/main_sim.cpp` + `pet_app` | the simulator |

**Source files are found automatically.** Every `.cpp` in `src/game/`, `src/game/features/`,
`src/ui/`, `src/ui/pages/` and `src/ui/overlays/` is built (on the board too). A new file is picked
up at the next build: no CMake edit needed. A new *folder* does need adding to the lists in both
`CMakeLists.txt` and `platform/esp32/main/CMakeLists.txt`.

Two kinds of file are generated at build time, into `build/generated/`:

- `sprites.c/.h`: every PNG in `assets/sprites/` as C arrays (`tools/png2c.py`), each in the smallest format its colours allow (16 colours or fewer: 4 bits a pixel, with its own palette). Look one up with `sprite_get("name")`.
- `clips.c/.h`: every WAV in `src/audio/` as 16-bit samples (`tools/wav2c.py`). Look one up with `clip_get("name")`.

LVGL itself is downloaded on the first `cmake` and configured by [config/lv_conf.h](../../config/lv_conf.h).
The code uses C++20 on the desktop. ESP-IDF uses a newer C++ standard, so everything that builds in the simulator builds for the board.

## Tests

`tests/test_core.cpp` tests the game rules. See [Game.md](Game.md#tests). Run them after any change to `src/game/`:

```bash
cmake --build build -j && ctest --test-dir build --output-on-failure
```

The UI has no automatic tests. Check it in the simulator, or with headless screenshots ([UI.md](UI.md#seeing-your-page-without-clicking-around)).
