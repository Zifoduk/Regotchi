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
| Mouse | Touch: click, drag left/right to change page, stroke the cat to pet it |
| **S** / **T** | Shake the device / tap the desk (logs a glass of water) |
| **F** / **U** | Lay face down (starts a focus expedition) / pick it up |
| **H** / **D** / **W** | Skip ahead 1 hour / 1 day / 1 week |
| **M** | Game speed ×1 → ×60 → ×600 |
| **N** | Add a sample task |
| **P** | Print the game state to the terminal |
| **R** | Reset to a new game |
| **X** | Save a screenshot (BMP) |
| **Esc** | Quit |

The game is saved to `sim_save.txt` in the folder you run it from. Useful options:

- `--fresh` starts a new game.
- `--start "2026-12-14 06:55"` sets the clock.
- `--zoom 2` makes a bigger window.

Headless mode is for automated checks and screenshots:

```bash
./build/tamagotchi_sim --headless --start "2026-12-12 10:30" \
  --script "wait 1000; tap 233 300; drag 420 230 40 230 250; shot water.bmp; print"
```

## Tests

```bash
ctest --test-dir build          # or ./build/core_tests for details
```

## Layout

```
src/core/       game rules: stats, trackers, weight, streaks, quests, boss (no graphics, unit-tested)
src/core/balance.hpp   every tunable number
src/ui/         LVGL screens: home (cat + ring) and the tracker pages
src/hal/        what the app needs from hardware (time, brightness, sound, storage)
platform/sim/   SDL2 desktop simulator
tests/          unit tests for src/core
assets/sprites/art/          your sprites (win over placeholders)
assets/sprites/placeholder/  generated stand-ins (tools/make_placeholders.py)
tools/          sprite generator and PNG to C converter
config/lv_conf.h            LVGL settings
```

When the board arrives, `platform/esp32/` will implement `hal::Platform` and register the display (CO5300 over QSPI) and touch with LVGL. Nothing in `src/` should need to change.
