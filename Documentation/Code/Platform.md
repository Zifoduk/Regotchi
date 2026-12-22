# Devices, builds and tests

## `hal::Platform`: what a device must provide

[src/hal/hal.hpp](../../src/hal/hal.hpp) lists everything the app needs from a device, as a
class with *virtual* functions (functions each device fills in its own way):

| Function | Simulator | Board |
| :--- | :--- | :--- |
| `local_time()` | a game clock you can speed up and skip | the RTC chip (PCF85063), corrected from the internet when on Wi-Fi |
| `set_brightness(level)` | darkens the window | the AMOLED panel |
| `set_screen_turning(on)` | Settings > Turn screen: whether the pretend tilt turns the picture | the same, for `board_display_turn.*` (see "Turning the screen to stay upright") |
| `tone(hz, ms)`, `play_clip(...)` | your speakers (SDL audio) | the ES8311 speaker |
| `load(text)` / `save(text)` | `sim_save.txt` | flash (NVS) |
| `load_backup(text)` / `save_backup(text)` | `sim_save.txt.backup` | flash (NVS, key `backup`) |
| `speech_begin()` / `speech_end(text)` | canned phrases | not yet (no speech-to-text) |
| `calibrate_motion()` | nothing | records which way is "face up" |
| `calibrate_upright()` | takes the pretend tilt as straight (until the simulator closes) | Settings > Set upright: records the angle the board is held at as straight, kept in NVS (`imu` namespace, key `upright`) |
| `battery()` | a pretend battery (key **C**, or the script command `battery 9 plugged`) | the AXP2101 power chip (`board_power.*`), re-read every 5 s |
| `battery_history()` | 30 made-up hours of use and a charge, ending at the pretend battery's charge | the battery log in flash (`board_battery_log.*`) |
| `wifi_...()` (scan, join, forget, status) | made-up networks; any password connects | Wi-Fi (`board_wifi.*`); remembered networks are kept in flash |

The display and touch screen aren't in this list: each platform connects them to LVGL directly.
Motion gestures (shake, face down, pick up) come in the other direction: the platform
calls `app_on_motion(...)`.

[audio_mixer.hpp](../../src/hal/audio_mixer.hpp) turns queued beeps and sound clips into audio
samples. Both platforms use it.

### Turning the screen to stay upright

[screen_turn.hpp](../../src/hal/screen_turn.hpp) turns the picture, to any angle, so it stays upright whichever
way the device is stood or held. It is all done by the platform; the UI knows nothing about it. LVGL still draws
the screen upright; the platform keeps a copy of the whole screen, sends it to the panel turned by the angle, and
turns each touch back the other way before LVGL sees it. `TurnFollower` works the angle out from the direction
of gravity across the screen: it ignores wobbles under 3°, keeps the angle while the device lies flat, and glides
to a new angle instead of jumping. The case has 14 flat sides; both platforms set it to stop only on whole steps of
half a side (`kTurnCaseStepDeg`, 360° / 28 ≈ 12.9°, counted from upright). It moves to the next step once the tilt
is more than half a step plus 3° away, so it doesn't flick back and forth between two steps. Both platforms use it, so the simulator shows exactly what the board does.

- **Simulator:** keys **[** and **]** turn the pretend device one side of the case either way; the script command `tilt DEG`
  sets the angle. Screenshots show the panel as turned.
- **Board** (`board_display_turn.*`): see the table below. While the picture is turned, every change costs more
  than upright: a change is sent as the box round it, turned, and a change of angle sends the whole screen.
  Upright (0°), strips go to the panel exactly as before.

## `src/app.cpp`: the glue

Each platform's `main` sets up the screen and touch, then calls:

- `app_init(platform)`: loads the save (or starts a new game), builds the UI with `ui::init`, and
  starts a once-a-second timer that runs `game.tick()` and `ui::update()`. If there is a save but the game
  can't read it (it is from newer firmware, or damaged), it is first copied to the backup slot, so the new
  game doesn't save over it. `app_restore_backup()` (the `restore` console command, key **B** in the
  simulator) swaps the game and the backup, if this firmware can read the backup. Restoring again swaps them back.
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

`--headless --script "..."` runs without a window, for screenshots and quick checks. The script command
`tour DIR` visits every page and every overlay a tap can open (from the lists in `page_list.cpp`) and saves a
screenshot of each into `DIR`; `screen NAME` goes to one of them. They use `app_debug_screens()` and
`app_debug_show()` in `app.cpp`, which call `ui::screen_names()` and `ui::show_screen()`.
`tilt DEG` turns the pretend device (see "Turning the screen to stay upright" above).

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
| `main/board_imu.*` | the motion sensor (QMI8658), turned into the four gestures, and gravity across the screen for turning the picture. Which chip axis is which panel axis is set at the top of the file and was worked out from the board's readings (see the comment there): turned clockwise, the `imu` console command's `turn` should go down. Settings > Set upright (or the `upright` command) records an offset, so that whatever the owner calls straight reads 0, plus a quarter turn clockwise because the device's top is 90° clockwise from the screen's (`kDeviceTopDeg`; the simulator has no such offset); `upright DEG` turns that offset DEG degrees clockwise |
| `main/board_display_turn.*` | turns the picture to stay upright ([screen_turn.hpp](../../src/hal/screen_turn.hpp)). It hooks the display adapter's `custom_draw_bitmap`: each strip LVGL draws is copied into a full-screen picture in PSRAM (434 KB); upright, the strip goes on unchanged; turned, the frame's changed area is drawn turned from the picture and sent in bands of up to 466 × 50 pixels, trimmed to the circle. It also turns touches back. Pauses while the panel is off. Settings > Turn screen switches it (`app.cpp` passes the setting on through `set_screen_turning`). The `turn` console command shows the angle; `turn off` / `turn on` switch it until the setting next changes or the board restarts |
| `main/board_power.*` | the battery: the AXP2101 power chip's fuel gauge (percentage), the battery voltage and USB power, on the shared I2C bus. It turns the gauge and the voltage measurement on at start-up. It also notes what turned the board on (register 0x20: the PWR button, USB power, a battery connected...) and stops a long press of PWR turning the board off (register 0x22 bit 1), since a case may cover the buttons or press on them: the board then turns off only when the battery runs flat, and USB power turns it back on. The gauge's percentage can be far off until it has learned the battery, so the voltage is logged too. Check with the `battery` console command, which also prints what turned the board on |
| `main/board_battery_log.*` | the battery log: a sample of the charge, battery voltage, USB power and screen brightness every 5 minutes (and at start-up and when USB power comes or goes), the last 2 days kept in flash (NVS namespace `batlog`, one key per hour so each sample rewrites only ~100 bytes). The `batterylog` console command prints it as CSV; `tools/esp32.sh batterylog` saves it and works out the drain per hour ([tools/battery_log.py](../../tools/battery_log.py)). The voltage is kept in the sample's spare byte, in 6 mV steps above 2800 mV, so older samples (0 there, no voltage) still read correctly. With voltages, the tool also estimates the charge from a typical LiPo curve (`LIPO_CURVE`) and the current in mA (`--capacity-mah`, 2000 by default for the LP103454 cell) |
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

The UI has one automatic test, the **smoke test** ([tools/smoke_test.py](../../tools/smoke_test.py)), which
`ctest` also runs. It starts the simulator headless twice, once with a new game and once with the 9-day save in
`tests/saves/v1_full.txt`. Each time it runs `tour`, then a few real taps (adding tasks, drinking, the alarm).
A third run checks the backup: an unreadable save is kept as the backup, and restoring it swaps it back in.
It fails if the simulator crashes or reports an error, if LVGL logs a warning, if the old save doesn't load, or
if a screenshot is missing or blank. It doesn't know what a page *should* look like: look at the screenshots in
`build/smoke/` yourself after changing a screen. A new page or overlay is included automatically once it is in
`page_list.cpp`. Overlays that open by themselves (`show_when`, such as Alarm ringing) are not in the tour;
add a script step that makes them appear, as the alarm one does with `key a`.

To check a screen in more detail, see headless screenshots ([UI.md](UI.md#seeing-your-page-without-clicking-around)).

## Continuous integration

[.github/workflows/ci.yml](../../.github/workflows/ci.yml) runs on every push and pull request:

| Job | Does |
| :--- | :--- |
| Simulator, tests and smoke test | builds with `-DWARNINGS_AS_ERRORS=ON` (any warning in `src/` fails), runs `ctest`, and keeps the smoke test screenshots as a download (`smoke-screenshots`) |
| Tests with sanitizers | the same tests built with AddressSanitizer and UndefinedBehaviorSanitizer, which catch memory bugs that only crash sometimes. It doesn't block a push yet (`continue-on-error`) |
| Board firmware | `tools/esp32.sh build` in Espressif's ESP-IDF v5.5.5 container |

To check locally what the first job checks:

```bash
cmake -S . -B build -DWARNINGS_AS_ERRORS=ON && cmake --build build -j && ctest --test-dir build --output-on-failure
```
