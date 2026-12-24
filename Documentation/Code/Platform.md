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
| `speech_problem()`, `speech_begin()` / `speech_end()` / `speech_cancel()`, `speech_status()` | canned phrases, after a moment | the microphone and a speech server over Wi-Fi (`board_voice.*`). Nothing waits: the New task overlay asks `speech_status()` until the words are there |
| `calibrate_motion()` | nothing | records which way is "face up" |
| `calibrate_upright()` | takes the pretend tilt as straight (until the simulator closes) | Settings > Set upright: records the angle the board is held at as straight, kept in NVS (`imu` namespace, key `upright`) |
| `battery()` | a pretend battery (key **C**, or the script command `battery 9 plugged`) | the AXP2101 power chip (`board_power.*`), re-read every 5 s |
| `battery_history()` | 30 made-up hours of use and a charge, ending at the pretend battery's charge | the battery log in flash (`board_battery_log.*`) |
| `wifi_...()` (scan, join, forget, status) | made-up networks; any password connects | Wi-Fi (`board_wifi.*`); remembered networks are kept in flash |
| `run_storage_job(job)` | runs it straight away | on the storage task (`board_card.cpp`, 5 KB stack in internal RAM): one job at a time |
| `run_network_job(job)`, `http_get(url, from, piece)` | runs it straight away; a plain HTTP/1.0 client over a socket (`http://` only), following redirects | a task started for each job (`board_wifi.cpp`, 8 KB stack in internal RAM, only while a download runs); `esp_http_client` over HTTP or HTTPS (ESP-IDF's common root certificates; mbedTLS's buffers in PSRAM), following redirects, with a `Range` header to go on from byte `from`, and the radio's power saving off while it fetches |
| `firmware_version()`, `firmware_begin/write/finish/abort()`, `restart()`, `firmware_on_trial()`, `firmware_failed_version()` | version `sim`; takes any firmware and throws it away; `restart()` only prints | `esp_ota_*`: writes the app slot not running and starts it next; `restart()` is `esp_restart()` (see "Updates" below) |
| `card()`, `card_space()` | the folder `sim_card/` (or `--card DIR`); the headless runs have no card unless given `--card` | the microSD card, FAT32, mounted at `/sdcard` (`board_card.*`); `nullptr` when there is none |

The display and touch screen aren't in this list: each platform connects them to LVGL directly.
Motion gestures (shake, face down, pick up) come in the other direction: the platform
calls `app_on_motion(...)`.

The save itself goes through [src/save_store.hpp](../../src/save_store.hpp), not straight to `save()`: it keeps it
on the memory card (`PET/SAVE.TXT`, the one before as `SAVE.BAK`, a snapshot a day in `PET/SNAP/`, the backup slot
as `PET/BACKUP.TXT`, and the days the save no longer keeps in `PET/DAYS.TXT`), and uses `load()`/`save()` above as the **mirror**, written with every save under 24 KB and
always without a card. Each stored save ends with `stored N`, and loading takes the copy with the highest N, so the
mirror wins if the card was out. Saves are written on the storage task.

`card()` returns a `hal::CardFolder` ([card_folder.hpp](../../src/hal/card_folder.hpp)), the same code on both
platforms: whole-file reads and writes, reading part of a file, folders, sizes. Paths are relative to the card's
root with 8.3 names in capitals (`PET/SAVE.TXT`). A write goes to a temporary file first (`SAVE~.TXT` for
`SAVE.TXT`: each file has its own) and replaces the old file only once it is complete on the card, so a power cut
never leaves half a file. SD cards can pause for 100 ms or more: never call it while LVGL draws.

### Updates

The flash has two app slots, `ota_0` and `ota_1` (7.5 MB each, [partitions.csv](../../platform/esp32/partitions.csv)).
An update (an `UPDATE/` folder on the memory card, made by `tools/esp32.sh package`; the package and its checks are
[update_package.hpp](../../src/hal/update_package.hpp)) is written to the slot not running, and the device restarts
into it. A new firmware is **on trial**: `main_esp32.cpp` keeps it (`esp_ota_mark_app_valid_cancel_rollback()`)
once it has run for 10 seconds (`kTrialSeconds`) with the screen being drawn. If it crashes or restarts before then, the bootloader goes back to
the old slot (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`) and remembers the failed version, which
`firmware_failed_version()` reports. [src/ui/updates.cpp](../../src/ui/updates.cpp) does the rest: it offers the
update, applies it on the storage task, and at the next start tidies up or puts the old asset pack back. A firmware
flashed over USB always goes into `ota_0` and starts there.

An update must be **signed** with one of your keys, the master key or GitHub Actions' (`tools/make_update.py` signs it; [update_keys.hpp](../../src/hal/update_keys.hpp)
holds the public keys the firmware trusts; the desktop builds also trust the tests' key, `tests/update_test_key.txt`,
through `PET_TRUST_TEST_KEY`, so the smoke test can sign its own) and newer than the last one installed.

An update can also be **downloaded over Wi-Fi**: by itself once a day from the update server (`update server URL`
on the board's console or in a simulator script, kept on the card as `PET/SERVER.TXT`; Settings > Updates has
**Check now**), or once with `update get URL` (`update URL` in a simulator script), for example from a computer
running `tools/esp32.sh serve`. The server can be GitHub: pushing a version tag
([release.yml](../../.github/workflows/release.yml)) or `tools/esp32.sh release VERSION` publishes a signed update as a GitHub release, and
`https://github.com/OWNER/REPO/releases/latest/download/` always serves the newest. The board fetches `http://` and `https://` and follows redirects; the simulator
fetches `http://` only (its script command `wifi NAME` joins the pretend Wi-Fi, which the daily check needs). [update_download.hpp](../../src/hal/update_download.hpp)
fetches the manifest, then each file into `UPDATE/` on the card, 64 KB at a time through the storage task, going on
where it stopped after a break; it checks each file's SHA-256 and writes the manifest last. It runs as a network job,
so saves and art keep loading while it downloads. The update is then offered as one found at start-up.

**What's new:** [tools/changelog.py](../../tools/changelog.py) turns [CHANGELOG.md](../../CHANGELOG.md) into C++ in both
builds, so a firmware carries the changes of every release up to its own.
[release_notes.hpp](../../src/hal/release_notes.hpp) picks those since the version the device had: the one in
`PET/SEEN.TXT` on the card (the last whose changes were dismissed) or, the first time, the one `PET/UPDATES.TXT` says
the update replaced. Only release versions (`v1.0.2`) count, not builds in between. To see it in the simulator, run it
with `--firmware v1.1.0` and `v1.0.0` in `sim_card/PET/SEEN.TXT`.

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
| `main/main_esp32.cpp` | `app_main`: start-up, the `hal::Platform` for the board, the USB serial console. At start-up, before Wi-Fi, it gives LVGL two strip buffers of 24 rows (22 KB each) in internal DMA-capable RAM in place of the board package's PSRAM ones: they draw faster and go to the panel without a copy. The `perf` console command prints the frame rate, each frame's time, the flush time and the drawing time per strip; `mem` the free RAM, the lowest since the last `mem` and the largest blocks, then what holds PSRAM (LVGL's memory and its most since the last `mem`, and the art) (start-up prints internal RAM's lowest in each of its steps); `save` how long a save takes, `save cut` saves again and again for the reset test (D57); `update` the app slot and its state, `update copy` a test of writing a firmware (see "Updates" above); `open NAME` opens a page or overlay and times the opening call and its frames, `wake` wakes the screen as a reminder does, `room on\|off` hides the room's sprites to measure what they cost (D67, D68) |
| `main/board_clock.*` | the RTC clock |
| `main/board_card.*` | the microSD card (SDMMC, 1 bit, 20 MHz). Mounted at start-up, after Wi-Fi and before the game; **never formatted** (a card that won't mount, e.g. exFAT, leaves the device running without one). The `sd` console command shows the card, its space and a speed test, or, if it won't mount, reads its first sectors and says which file system it has |
| `main/board_wifi.*` | Wi-Fi (remembered networks in NVS, tried in turn by a background task, which also runs the scans for the Wi-Fi screen) and internet time (SNTP), which sets the RTC from the main loop |
| `main/board_voice.*` | speech to text. A task that lives only while the button is held records the microphone (the ES7210 chip) into PSRAM, at most 10 s (312 KB). It shares the speaker's clock, so it records at 22050 Hz and is brought down to 16000 Hz on the way. A network job then posts it as a WAV file to `/v1/audio/transcriptions` ([voice_request.hpp](../../src/hal/voice_request.hpp) builds the request and reads the answer). The server, key and model are in NVS (namespace `voice`), set with the `voice` console command; `voice test` tries it all |
| `main/board_lvgl_memory.cpp` | puts LVGL's memory in PSRAM, so internal RAM stays free for the display (its strip buffers, and the turned picture's two bands) and Wi-Fi. The code runs from PSRAM, but the read-only data (the pictures and sounds) stays in flash, so most of PSRAM is free for the swipe snapshots (see `sdkconfig.defaults`). For the same reason LVGL's code runs from flash, not internal RAM (`LV_ATTRIBUTE_FAST_MEM_USE_IRAM` off). Check with the `mem` console command |
| `main/board_audio.*` | the speaker, on a background task |
| `main/board_imu.*` | the motion sensor (QMI8658), turned into the four gestures, and gravity across the screen for turning the picture. Which chip axis is which panel axis is set at the top of the file and was worked out from the board's readings (see the comment there): turned clockwise, the `imu` console command's `turn` should go down. Settings > Set upright (or the `upright` command) records an offset, so that whatever the owner calls straight reads 0, plus a quarter turn clockwise because the device's top is 90° clockwise from the screen's (`kDeviceTopDeg`; the simulator has no such offset); `upright DEG` turns that offset DEG degrees clockwise |
| `main/board_display_turn.*` | turns the picture to stay upright ([screen_turn.hpp](../../src/hal/screen_turn.hpp)). It hooks the display adapter's `custom_draw_bitmap`: each strip LVGL draws is copied into a full-screen picture in PSRAM (434 KB); upright, the strip goes on unchanged; turned, the frame's changed area is drawn turned from the picture and sent in bands of up to 466 × 16 pixels, trimmed to the circle. The two band buffers are in internal RAM (15 KB each) and used in turn, so one is turned while the other is sent; at 0° and 180° a row is copied straight. The panel driver then sends them without copying (a PSRAM band would be copied into a borrowed internal block each time). It also turns touches back. Pauses while the panel is off. Settings > Turn screen switches it (`app.cpp` passes the setting on through `set_screen_turning`). The `turn` console command shows the angle; `turn off` / `turn on` switch it until the setting next changes or the board restarts; `turn DEG` holds the picture at an angle for measuring |
| `main/board_power.*` | the battery: the AXP2101 power chip's fuel gauge (percentage), the battery voltage and USB power, on the shared I2C bus. It turns the gauge and the voltage measurement on at start-up. It also notes what turned the board on (register 0x20: the PWR button, USB power, a battery connected...) and stops a long press of PWR turning the board off (register 0x22 bit 1), since a case may cover the buttons or press on them: the board then turns off only when the battery runs flat, and USB power turns it back on. The gauge's percentage can be far off until it has learned the battery, so the voltage is logged too. Check with the `battery` console command, which also prints what turned the board on |
| `main/board_watchdog.*` | freeze recovery: ESP-IDF's task watchdog restarts the board when the main loop, the screen's task or a whole core has been stuck for about a minute (`kFreezeSeconds`; long, because writing an update can keep the main loop waiting). LVGL's task is watched through an LVGL timer that beats once a second: the main loop only feeds the watchdog while it beats. Start-up is covered too, and a display that won't start restarts the board. A start after a freeze, a crash or a power dip adds a line to `PET/RESTARTS.TXT` on the card. The `freeze` and `freeze screen` console commands test it |
| `main/board_battery_log.*` | the battery log: a sample of the charge, battery voltage, USB power and screen brightness every 5 minutes (and at start-up and when USB power comes or goes), the last 2 days kept in flash (NVS namespace `batlog`, one key per hour so each sample rewrites only ~100 bytes). The `batterylog` console command prints it as CSV; `tools/esp32.sh batterylog` saves it and works out the drain per hour ([tools/battery_log.py](../../tools/battery_log.py)). The voltage is kept in the sample's spare byte, in 6 mV steps above 2800 mV, so older samples (0 there, no voltage) still read correctly. With voltages, the tool also estimates the charge from a typical LiPo curve (`LIPO_CURVE`) and the current in mA (`--capacity-mah`, 2000 by default for the LP103454 cell) |
| `main/CMakeLists.txt` | which files to build; it builds the same `src/` as the simulator |

`tools/esp32.sh flash` builds, flashes, sets the board's clock and opens the serial monitor. The
console commands are in the main README.

`tools/esp32.sh look SAVE` builds a **look-only** firmware into `platform/esp32/build_look/`: this branch's game
with the save file `SAVE` built in (`PET_LOOK_ONLY`; [tools/look_only/sample_save.txt](../../tools/look_only/sample_save.txt)
is a furnished one). It never saves and never marks itself good. It is packaged with the asset pack, each build
with its own version, into `build/look/UPDATE`: serve it and install it with `update check` and `update install`.
The next restart rolls the board back to its own firmware and pack, with its game untouched. It is for measuring
new screens on the board without installing them (D68).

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

- `sprites.c/.h`: the PNGs in `assets/sprites/` as C arrays (`tools/png2c.py`), each in the smallest format its colours allow (16 colours or fewer: 4 bits a pixel, with its own palette). Look one up with `sprite_get("name")`; `sprite_known("name")` says whether the art has that name at all.
- `clips.c/.h`: the WAVs in `src/audio/` as 16-bit samples (`tools/wav2c.py`). Look one up with `clip_get("name")`.

**What is built in** is set by `PET_BUILTIN_ART`: `all`, or `fallback`, a small set (icons, items, bosses and the
idle cat of each life stage, about 210 KB, and no sound clips). The rest then comes from the **asset pack**,
`build/card/ASSETS.PAK` (`tools/make_pack.py`: every sprite and clip, in the same formats), on the memory card.
The simulator builds `fallback` and copies the pack into its card folder when it changes, so it uses the pack every
day. The board builds `fallback` too, now that its card holds the pack (firmware about 2.5 MB instead of 7.3 MB;
`idf.py -DPET_BUILTIN_ART=all build` for a board without one). A firmware and the pack it was built with go together:
install both with one update package (`tools/esp32.sh package`, then `serve` and `update get`, or a card reader),
since a pack from an older build lacks the newer pictures. [src/ui/assets.cpp](../../src/ui/assets.cpp) looks every sprite and clip up: built in
first, then the pack, which it reads on the storage task (`run_storage_job`) and keeps in PSRAM while an image shows
it (see [UI.md](UI.md#sprites)). The pack's layout is in [src/hal/asset_pack.hpp](../../src/hal/asset_pack.hpp).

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

[.github/workflows/ci.yml](../../.github/workflows/ci.yml) runs on every push and pull request, and before a release:

| Job | Does |
| :--- | :--- |
| Simulator, tests and smoke test | builds with `-DWARNINGS_AS_ERRORS=ON` (any warning in `src/` fails), runs `ctest`, and keeps the smoke test screenshots as a download (`smoke-screenshots`) |
| Tests with sanitizers | the same tests built with AddressSanitizer and UndefinedBehaviorSanitizer, which catch memory bugs that only crash sometimes. It doesn't block a push yet (`continue-on-error`) |
| Board firmware | `tools/esp32.sh build` in Espressif's ESP-IDF v5.5.5 container |

[release.yml](../../.github/workflows/release.yml) runs when a version tag is pushed (`v1.0.2`): CI, a build of the
firmware and the asset pack, then, once you approve it, signing and publishing ([release.py](../../tools/release.py)).

To check locally what the first job checks:

```bash
cmake -S . -B build -DWARNINGS_AS_ERRORS=ON && cmake --build build -j && ctest --test-dir build --output-on-failure
```
