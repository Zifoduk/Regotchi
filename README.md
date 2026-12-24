# Desk Tamagotchi

A round desk pet for the Waveshare 1.75" AMOLED ESP32-S3 board. A pixel cat's health, mood and body reflect your real habits: water, vitamins, activity, tasks and weight.

- [Product idea](Documentation/Idea.md)
- [Decisions and defaults](Documentation/Decisions.md)
- [Art style guide](Documentation/Art/8bit_Pet_Character.md)
- [How the code works](Documentation/Code/README.md)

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
| Mouse | Touch: click, drag left/right to change page, stroke the cat to pet it, hold the mic button on New task (or tap **Type** there) |
| **S** | Shake the device |
| **F** / **U** | Lay face down (screen off) / pick it up |
| **G** / **H** / **D** / **W** | Skip ahead 10 minutes / 1 hour / 1 day / 1 week |
| **M** | Game speed ×1 → ×60 → ×600 |
| **N** | Add a sample task |
| **A** | Ring the alarm now |
| **B** | Swap the game and the backup save (`sim_save.txt.backup`, a save the simulator couldn't read) |
| **C** | Change the pretend battery: 80%, 35%, 9%, 9% plugged in, full and plugged in, no battery |
| **[** / **]** | Turn the device one side of its 14-sided case left / right (the picture turns to stay upright) |
| **P** | Print the game state to the terminal |
| **R** | Reset to a new game |
| **X** | Save a screenshot (BMP) |
| **Esc** | Quit |

The simulator has no microphone: each voice recording on the New task screen "hears" the next of a few canned phrases.

The game is saved to `sim_save.txt` in the folder you run it from. Useful options:

- `--fresh` starts a new game.
- `--start "2026-12-14 06:55"` sets the clock.
- `--zoom 2` makes a bigger window.
- `--card DIR` uses another folder as the memory card (the default is `sim_card/` in the same folder). The simulator puts the asset pack (`build/card/ASSETS.PAK`, most of the art) on it when it changes.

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

Script commands, separated by `;`: `wait MS`, `tap X Y`, `hold X Y MS`, `drag X1 Y1 X2 Y2 MS`, `key C`, `advance MINUTES`, `say TEXT` (what the next voice recording hears; `say -` makes it fail), `shot FILE`, `print`, `assets` (what art is loaded from the card), `screen NAME` (go to a page or open an overlay by its name, e.g. `screen Weight plan`), `tour DIR` (a screenshot of every page and overlay, saved in `DIR`).

## Tests

```bash
ctest --test-dir build          # or ./build/core_tests for details
```

`ctest` runs two tests:

- `core_tests`: the game rules, including loading every old save in `tests/saves/`.
- `smoke_test`: runs the simulator headless, visits every page and overlay, and checks the screenshots. Its screenshots stay in `build/smoke/` for you to look through.

GitHub Actions (`.github/workflows/ci.yml`) runs both on every push, with warnings as errors, and also builds the board firmware.

## Layout

```
src/game/          game rules, no graphics (unit-tested). game.hpp is the table of contents
src/game/features/ one file per feature: water, vitamins, activity, weight, tasks, rewards, quests...
src/game/balance.hpp   every tunable number
src/ui/            LVGL screens: page.hpp (what pages use), page_list.cpp (where pages sit),
                   widgets, pop-ups, sounds
src/ui/pages/      one file per page, plus page_template.cpp to copy for a new one
src/ui/overlays/   full-screen pop-ups: Progress, New task, Alarm ringing
src/hal/           what the app needs from hardware (time, brightness, sound, storage)
platform/sim/      SDL2 desktop simulator
platform/esp32/    ESP-IDF firmware for the board
tests/             unit tests for src/game, and old saves that must keep loading (tests/saves/)
assets/sprites/art/          your sprites (win over placeholders)
assets/sprites/placeholder/  generated stand-ins (tools/make_placeholders.py)
tools/             sprite generator, PNG/WAV to C converters, hot reload, flashing
config/lv_conf.h   LVGL settings
```

**How the code fits together, and how to change it:** [Documentation/Code](Documentation/Code/README.md).
To add a page, see [Adding a page](Documentation/Code/UI.md#adding-a-page). Before changing code, read the [coding rules](Documentation/Code/Coding_standards.md).

## Run on the board

`platform/esp32/` is an ESP-IDF project for the Waveshare ESP32-S3-Touch-AMOLED-1.75. It uses Waveshare's board package for the display, touch and speaker, and compiles the same `src/` as the simulator.

```bash
git clone -b v5.5.5 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf   # once
~/esp/esp-idf/install.sh esp32s3                                                        # once
sudo usermod -aG dialout $USER                       # once, then log out and back in (USB port access)

tools/esp32.sh flash      # build, flash, set the board's clock from this PC, then exit (add --monitor to open the serial monitor)
```

`tools/esp32.sh` also has `build`, `monitor`, `time` (set the clock again) and `erase` (wipe the flash and the saved game). The game is saved in flash (NVS) and survives reflashing.

In the serial monitor (Ctrl+] quits) you can type commands: `shake`, `tap`, `facedown`, `pickup`, `task`, `print`, `reset`, `restore` (swap the game and the backup: a save the firmware couldn't read, kept instead of being overwritten), `time YYYY-MM-DD HH:MM`, `vol 0..100`, `mem`, `battery`, which prints the charge, the battery voltage and whether USB power is in, `batterylog` (or `batterylog clear`), which prints the battery log (below), `calibrate`, `upright` (hold the board the way that should count as straight, like Settings > Set upright) or `upright DEG` (turn what counts as straight DEG degrees clockwise, e.g. `upright 90`), `imu`, which streams accelerometer readings for tuning the gesture thresholds in [platform/esp32/main/board_imu.cpp](platform/esp32/main/board_imu.cpp) (and shows the angle the picture would turn to), `turn` (or `turn on` / `turn off`), which shows the angle the picture is turned to, or switches turning on or off until the next restart (Settings > Turn screen is the lasting switch), `turn DEG`, which holds the picture at an angle (to measure drawing there), `perf`, which prints the drawing speed (frames per second, time per frame) once a second, `save`, which times a save, `freeze` (or `freeze screen`), which freezes the board on purpose, to check that it restarts by itself after about a minute, `sd`, which shows the memory card, its free space and its read and write speed (or why it won't mount), `assets`, which shows what art is loaded from the card, `update`, which shows which app slot runs, its version and whether it is on trial, `update copy`, which tests the update machinery without a card (it copies the running firmware into the other slot, saves the game and restarts into the copy, which must pass its 10-second trial), `swipe left/right/up/down`, which changes page as a swipe would, `open NAME` (e.g. `open Shop`, `open Progress`), which opens a page or overlay and times it, `room on` / `room off`, which shows or hides the room's sprites, and `wake`, which wakes the screen as a reminder does (console commands don't count as touches, so send `wake` or `pickup` first or the screen dims and goes back to Home; `pickup` can also start a ceremony, `wake` doesn't).

**Updates from GitHub:** say what is new in [CHANGELOG.md](CHANGELOG.md) (a release can't be built without its section), then push a tag (`git tag v1.0.2 && git push origin v1.0.2`) and approve the run on the repository's Actions page: GitHub tests, builds, signs and publishes the release. `tools/esp32.sh release v1.0.2` does the same from this computer, signed with the master key (it needs [GitHub's `gh` tool](https://cli.github.com), logged in; add `--dry-run` to only build and sign). Tell the board once where to look, on its console: `update server https://github.com/OWNER/REPO/releases/latest/download/`. It then checks once a day, or with **Settings > Updates > Check now**, and asks before installing. After the update, the **What's new** screen lists the changes of every release since the version it had. [How updates work](Documentation/Storage_and_speed_plan.md#6-updates-built-for-ota).

**Settings > Battery** shows the charge over the last 24 hours and how long the battery should last, worked out from how fast it has been draining. For the raw numbers, plug the board in and run `tools/esp32.sh batterylog`. The board samples the charge every 5 minutes and keeps the last 2 days in flash, so the log survives the battery running flat. The tool saves it to `battery_log.csv` in the current folder and prints the drain per hour with the screen on, dimmed and off, and how long a full charge would last. It works this out from the power chip's percentage and, as a check, from the battery voltage, which it also turns into a current in mA (`--capacity-mah` for a battery other than 2000 mAh). Add `--clear` to start a fresh log afterwards. `python3 tools/battery_log.py --summary FILE` summarises a saved file again.

If face down or pick up misbehave, calibrate the motion sensor: lay the device flat, screen up, and tap **Settings > Calibrate motion** (or send `calibrate`). It is measured 2 s after the tap and kept in flash.

The clock is kept by the board's RTC in local time. Add your Wi-Fi once in **Settings > Wi-Fi**: pick a network and type its password (up to 5 networks are remembered, newest tried first; open one again to forget it). The board then connects by itself after every restart and sets the clock from the internet about once an hour, including daylight saving (UK time; change `kTimezone` in [board_wifi.cpp](platform/esp32/main/board_wifi.cpp) for elsewhere). Without Wi-Fi, run `tools/esp32.sh time` after the clocks change.

**Voice tasks** need a speech server: the board records up to 10 seconds and sends them over Wi-Fi to a server that speaks OpenAI's transcription API, such as [Speaches](https://github.com/speaches-ai/speaches) (Whisper) on a computer at home. Set it once on the board's console; it is kept in flash, never in the firmware:

```
voice server https://your-server.example     (the address without /v1/...)
voice key YOUR_KEY                           (the server's API key)
voice model Systran/faster-whisper-base.en   (this is the default; the server must have it downloaded)
voice test                                   (records 4 seconds and prints what it heard)
```

`voice` alone shows the settings (never the key), and `none` clears one. Use `https://` if the server is on the internet: the key goes with every request. The key is not encrypted on the board, so someone who has the board could read it out. Without a server or Wi-Fi, tap **Type** on New task and use the keyboard.
