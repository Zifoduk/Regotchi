# Desk Tamagotchi

A round desk pet for the Waveshare 1.75" AMOLED ESP32-S3 board. A pixel cat's health, mood and body reflect your real habits: water, vitamins, activity, tasks and weight.

- [Product idea](Documentation/Idea.md)
- [Decisions and defaults](Documentation/Decisions.md)
- [Art style guide](Documentation/Art/8bit_Pet_Character.md)

## Run the simulator

The whole app runs on a PC in a window that behaves like the round screen.

```bash
sudo dnf install SDL2-devel cmake gcc-c++ python3-pillow   # once
cmake -S . -B build                                        # first run downloads LVGL
cmake --build build -j
./build/tamagotchi_sim
```

| Input | Does |
| :--- | :--- |
| Mouse | Touch: click, drag left/right to change page, stroke the cat to pet it, hold the mic button on New task |
| **S** / **T** | Shake the device / tap the desk (logs a glass of water) |
| **F** / **U** | Lay face down (starts a focus expedition) / pick it up |
| **G** / **H** / **D** / **W** | Skip ahead 10 minutes / 1 hour / 1 day / 1 week |
| **M** | Game speed ×1 → ×60 → ×600 |
| **N** | Add a sample task |
| **P** | Print the game state to the terminal |
| **R** | Reset to a new game |
| **X** | Save a screenshot (BMP) |
| **Esc** | Quit |

There is no microphone in the simulator yet: each voice recording on the New task screen "hears" the next of a few canned phrases.

The game is saved to `sim_save.txt` in the folder you run it from. Useful options:

- `--fresh` starts a new game.
- `--start "2026-12-14 06:55"` sets the clock.
- `--zoom 2` makes a bigger window.

### Hot reload

```bash
python3 tools/sim_watch.py            # takes the same options, e.g. --fresh --zoom 2
```

Or in VS Code, choose **Simulator (hot reload)** in Run and Debug. Every time you save a source file, sprite or `CMakeLists.txt`, the simulator is rebuilt and restarted with the same game, clock, speed and window position. If the build fails, the errors are printed and the running simulator stays open. Closing the window stops the watcher. Use the plain **Simulator** configuration when you need breakpoints.

Headless mode is for automated checks and screenshots:

```bash
./build/tamagotchi_sim --headless --start "2026-12-12 10:30" \
  --script "wait 1000; tap 64 250; drag 100 233 400 233 300; shot tasks.bmp; print"
```

Script commands, separated by `;`: `wait MS`, `tap X Y`, `hold X Y MS`, `drag X1 Y1 X2 Y2 MS`, `key C`, `advance MINUTES`, `say TEXT` (what the next voice recording hears), `shot FILE`, `print`.

## Tests

```bash
ctest --test-dir build          # or ./build/core_tests for details
```

## Layout

```
src/core/       game rules: stats, trackers, activity timer, weight plan, streaks, quests, boss,
                spoken-task parser (no graphics, unit-tested)
src/core/balance.hpp   every tunable number
src/ui/         LVGL screens: ui_home (cat, ring, water and vitamin buttons), ui_pages (swipe pages),
                ui_overlays (Progress sheet, New task by voice)
src/hal/        what the app needs from hardware (time, brightness, sound, storage)
platform/sim/   SDL2 desktop simulator
tests/          unit tests for src/core
assets/sprites/art/          your sprites (win over placeholders)
assets/sprites/placeholder/  generated stand-ins (tools/make_placeholders.py)
tools/          sprite generator and PNG to C converter
config/lv_conf.h            LVGL settings
```

## Run on the board

`platform/esp32/` is an ESP-IDF project for the Waveshare ESP32-S3-Touch-AMOLED-1.75. It uses Waveshare's board package for the display, touch and speaker, and compiles the same `src/` as the simulator.

```bash
git clone -b v5.5.5 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf   # once
~/esp/esp-idf/install.sh esp32s3                                                        # once
sudo usermod -aG dialout $USER                       # once, then log out and back in (USB port access)

tools/esp32.sh flash      # build, flash, set the board's clock from this PC, open the serial monitor
```

`tools/esp32.sh` also has `build`, `monitor`, `time` (set the clock again) and `erase` (wipe the flash and the saved game). The game is saved in flash (NVS) and survives reflashing.

In the serial monitor (Ctrl+] quits) you can type commands: `shake`, `tap`, `facedown`, `pickup`, `task`, `print`, `reset`, `time YYYY-MM-DD HH:MM`, `vol 0..100`, `mem`, `calibrate`, and `imu`, which streams accelerometer readings for tuning the gesture thresholds in [platform/esp32/main/board_imu.cpp](platform/esp32/main/board_imu.cpp).

If face down or pick up misbehave, calibrate the motion sensor: lay the device flat, screen up, and tap **Settings > Calibrate motion** (or send `calibrate`). It is measured 2 s after the tap and kept in flash.

The clock is kept by the board's RTC in local time. It doesn't change for daylight saving by itself: run `tools/esp32.sh time` after the clocks change. Voice tasks don't work on the board yet (there is no speech-to-text backend).
