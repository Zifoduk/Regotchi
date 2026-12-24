# Storage, memory and drawing speed: groundwork plan

**Status:** in progress. Steps 1, 1b, 3 and 5 are done; steps 2 and 4 are done in code and wait for the board's card to be formatted FAT32 (section 8). This work comes **before** the economy overhaul
([Economy/Overhaul_plan.md](Economy/Overhaul_plan.md)), because the overhaul's art, history and save would not fit
the board as it is set up today. It is also the base for OTA updates, which will become a full feature later.

**Decisions so far**

| Question | Answer |
| :--- | :--- |
| The microSD card (64 GB) | Always in the device. It holds the save, the history and the art. Without it the device still runs, in a reduced mode |
| Card format | FAT32, formatted once on a PC. The device never formats the card itself |
| Scope | A groundwork phase first: SD card, an asset pack with a memory cache, the save on SD, a memory and speed budget. Then the economy |
| How art reaches the card | Through an update pipeline built so that OTA (over Wi-Fi) is only a new way of downloading. Until then, the same update is copied to the card with a card reader |

---

## 1. Where the board is today

Measured on the board on 2026-12-23 (firmware `f887e73`), with the `mem` and `perf` console commands and
`idf.py size`. Section 1.1 has the full measurements. This is the board **before** the swipe fix; section 1.2 has
what changed (PSRAM is no longer full, and the swipe snapshots work).

**The chip:** ESP32-S3, 512 KB of internal RAM, 8 MB of octal PSRAM, 16 MB of flash.

| | Size | Notes |
| :--- | ---: | :--- |
| Code (`.flash.text`) | 1.42 MB | |
| Read-only data (`.flash.rodata`) | 5.49 MB | mostly art: in the build before `f887e73` it was 5.1 MB, of which sprites **3.9 MB** and sound clips about **1 MB** |
| ... of the sprites: 6 full-screen backgrounds | **2.5 MB** | 466 × 466 RGB565, 434 KB each |
| ... the other 160 sprites | 1.4 MB | 4-bit indexed (I4), drawn 1:1 |
| Firmware file | 6.75 MB | in an 8 MB app partition: 1.26 MB (16 %) left |
| Flash not used | about 7.9 MB | after the 8 MB app partition |
| Save | NVS, 64 KB partition | shared with the backup, the battery log, Wi-Fi networks and the IMU calibration |

**PSRAM is full.** `CONFIG_SPIRAM_XIP_FROM_PSRAM` and `CONFIG_SPIRAM_RODATA` copy the code and read-only data into
PSRAM at start-up (fast to draw from, but 6.9 MB of the 8 MB). What is left holds LVGL's heap, the 434 KB picture
used to turn the screen, the 256 KB image cache and Wi-Fi buffers. After start-up only **224 KB** of PSRAM is free.
The build before `f887e73` had 675 KB free: every byte of art added to the firmware takes the same byte of PSRAM.

**Internal RAM is the scarcest memory.** The display needs a ~46 KB DMA-capable block for each frame, and Wi-Fi
needs its own. `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=1024` sends every allocation of 1 KB or less to internal RAM.
That includes each `std::map` node, each `DayLog`'s vectors and each task title.

**Drawing is careful, but the swipe snapshots no longer work.** Sprites are stored at the size they are drawn,
never scaled at run time, and backgrounds are RGB565 so they draw 1:1. Swipes are meant to slide a 434 KB snapshot
of each page instead of redrawing it, but with 224 KB of PSRAM free **every snapshot fails** (`lv_draw_buf_create_ex:
No memory` on every swipe). So every swipe frame redraws both pages live, at 3 to 6 frames a second.

**The SD slot:** SDMMC, 1 bit wide (CMD GPIO 1, CLK GPIO 2, D0 GPIO 3; nothing else uses these pins). It reads
about 3.6 MB/s (*measured* at 40 MHz with `read()`: Decisions_to_review.md D54), so a background takes about
0.12 s and a 2 KB icon 1.5 ms: **never** quick enough to load inside a 16 ms frame.

**Limits found in the software:**

- ESP-IDF 5.5's FatFs is built **without exFAT** (`FF_FS_EXFAT 0`), and 64 GB cards come as exFAT. The card must
  be formatted FAT32 (section 9).
- **Long file names are off** (`CONFIG_FATFS_LFN_NONE`): only 8.3 names, such as `SAVE.TXT`. The asset pack
  (section 3) needs only short names, so this can stay off and save the RAM long names would cost.
- The board package's `bsp_sdcard_mount()` can be configured to **format the card if mounting fails**. We mount the
  card ourselves with `format_if_mount_failed = false`, so a glitch can never wipe the save.

### 1.1 Measured baseline

Firmware `f887e73`, Wi-Fi started, at night (01:37), the screen kept awake with the `pickup` console command (console
commands don't count as touches, so without it the device dims after 20 s and goes back to Home after 60 s). Each
page was reached with the `swipe` command; `perf` reports once a second.

**Memory** (the same on every page, within a few KB):

| | Measured | Notes |
| :--- | ---: | :--- |
| PSRAM free | **224 KB** | 675 KB on the previous build (`f50c289`), which had less art |
| Internal RAM free | 103 to 135 KB | lowest on Home, Pomodoro and Weight plan (their animations hold buffers) |
| Internal RAM, lowest since start-up | 7.8 KB | a measuring mistake, found later: the real low is 36 KB (step 1 in section 8, and D58 in `Decisions_to_review.md`) |
| Largest DMA-capable internal block | 80 KB | above the 64 KB target |
| Static internal RAM (`idf.py size`) | 149 KB of 342 KB | `.text` 97 KB, `.bss` 29 KB, `.data` 23 KB |

**Drawing** (`frame` is the time LVGL spends on one frame; `px` is the changed pixels in it):

| Where | Frames a second | Frame time | Pixels a frame | Notes |
| :--- | ---: | ---: | ---: | :--- |
| Home, awake, idle | 1 to 2, bursts of 9 to 10 | **28 ms** for the 37,636 px area; 6 to 9 ms for the small bursts | 37,636 / 4,600 to 8,800 | the cat's area redraws about twice a second. On `f50c289` the same area took 18 ms |
| Home, dimmed | 1 to 2 | 23.5 ms | 37,248 | the dimming itself drew 2 frames of 127,000 px at 54 to 84 ms |
| Pomodoro, idle | 1 to 2 | 29 ms | 48,072 | |
| Weight plan, idle | 1 to 2 | 30 ms | 34,112 | |
| Activity, weigh-in, shop, cat status, tasks, alarm, settings | 0 | | | nothing redraws when idle: as it should be |
| **Any swipe** | **3 to 6** | **94 to 145 ms** (most 100 to 120) | 172,000 to 217,000 | every snapshot fails, so both pages are drawn live. On `f50c289` (snapshots also failing) swipes ran 48 to 63 ms |
| Waiting for the panel | | 0.0 to 0.1 ms a frame | | the panel is never the bottleneck: drawing is |

**What this changes in the plan**

- PSRAM is the first problem, not a future one. The asset pack (step 3) and taking art out of the firmware (step 4)
  free most of the 6.9 MB that XIP copies into PSRAM, and that alone brings the swipe snapshots back.
- Drawing got slower between `f50c289` and `f887e73` with the same pixels (Home's cat area: 18 to 28 ms; swipes: about
  55 to 110 ms). The likely cause is the tight PSRAM (the image cache and LVGL's heap squeezed), but this is not
  proven: step 4 measures it again once PSRAM is free.
- The 7.8 KB start-up low of internal RAM is a new item for step 1 (section 10). Done later: it was a measuring
  mistake, and the real low is 36 KB (D58).

### 1.2 First fixes: the swipe (done)

Three changes, each measured on the board before it was kept (the same `swipe` tour as in 1.1):

| Change | Why | Effect |
| :--- | :--- | :--- |
| **Read-only data stays in flash** (`CONFIG_SPIRAM_RODATA` and `XIP_FROM_PSRAM` off; the code still runs from PSRAM) | the 5.5 MB of pictures and sounds no longer fill PSRAM | PSRAM free **224 KB → 5.76 MB** (largest block 5.6 MB). The swipe snapshots work again: no `No memory` warnings. Home's idle frame 30 → 20 ms |
| **LVGL's two strip buffers in internal RAM** (24 rows, 22 KB each, `main_esp32.cpp`) | drawing into PSRAM was slow, and each PSRAM strip was copied again into a temporary internal buffer for the panel's DMA | a swipe frame's flush 24 → 14 ms |
| **One drawing thread** (`CONFIG_LV_DRAW_SW_DRAW_UNIT_CNT=1`) | the two threads mostly waited on each other | swipe frame 56 → 48 ms, and 8 KB of internal RAM back |

Tried and not kept: strips of 40 rows (no faster, and the largest internal block fell to 45 KB).

**Swipes now** (each sliding frame; the first frame of a swipe, which takes the two snapshots, is 100 to 120 ms):

| | Before | Now, nothing over the pages | Now, a full-screen overlay open |
| :--- | ---: | ---: | ---: |
| Upright | 94 to 145 ms (3 to 6 fps) | **36 to 37 ms (27 fps)** | 47 ms (21 fps) |
| Turned to any angle but 0 (Settings > Turn screen) | the same | about 60 ms (16 fps) | 74 ms (13.5 fps) |

**Saves.** A save is 1.4 to 1.6 KB. Writing it to NVS takes 4 to 7 ms, and about 1 time in 3 (when NVS starts a new
page) 25 to 30 ms, both before and after the change. With the pictures in flash, the caches are off while flash is
written, so for those milliseconds everything but code in internal RAM waits: drawing (already paused, a save holds
the LVGL lock), and the sound task, so a long sound such as the alarm can stutter during a save. Saves on the SD card
(step 5) don't turn the caches off.

**Where a swipe frame's time goes now** (LVGL's profiler, upright, nothing over the pages): about 10 ms walking the
objects for each of the 20 strips (38 µs an object: the objects and the code are both in PSRAM), 5 ms of layout
updates that should not happen while pages only slide, 4 ms in timers, 8 ms copying pixels, and about 14 ms handing
strips to the panel. Sending a full screen over the 40 MHz QSPI bus takes 21.7 ms by itself, so about 45 fps is the
ceiling for a full-screen frame.

### 1.3 Three drawing fixes (done)

Found while measuring 1.2, fixed and measured on the board (firmware after `f887e73`, the same `swipe` tour):

| Fix | What was wrong | Change | Effect |
| :--- | :--- | :--- | :--- |
| **Pages hidden under overlays** (`ui.cpp`, `hide_pages_under_overlays`) | the overlays are full-screen and opaque, but LVGL still drew the pages under them: the cat kept redrawing under the wrap-up card at night, and a swipe under an overlay cost about 10 ms more a frame | the page grid is hidden while any overlay is open | idle under an overlay: 1–2 frames a second of 20 ms → **nothing drawn**. A swipe under an overlay draws nothing |
| **No restyling when a swipe starts and ends** (`ui.cpp`, `create_pages`) | LVGL gives the tileview the "scrolled" state while it slides; the theme styles that state, and a style change makes LVGL restyle and lay out every object on every page | the theme's style for that state is removed (it only brightened the scrollbar, which is off) | objects marked for layout in a swipe: **about 1,900 → about 250** (counted with a temporary counter in LVGL) |
| **The turned picture** (`board_display_turn.cpp`, `screen_turn.hpp`) | at any angle but 0 every band was turned into a PSRAM buffer, and the SPI driver copied each into a 46 KB block of internal RAM it borrowed for each send, then waited | two 16-row bands in internal RAM (15 KB each), used in turn: the next band is turned while the last one is sent. At 0° and 180° a row is copied straight (forwards or backwards), with no sums per pixel | see below |

**Swipe frames now** (each sliding frame; the first frame of a swipe, which takes the snapshots, is still about
100 to 130 ms):

| | Before 1.2 | After 1.2 | Now |
| :--- | ---: | ---: | ---: |
| Upright | 94 to 145 ms | 36 to 64 ms | **38 to 45 ms** (Home idle 19.5 → 16 ms) |
| Turned 180° | 94 to 145 ms | 69 to 95 ms | **50 to 53 ms** |
| Turned any other angle (measured at −154°) | 94 to 145 ms | 69 to 95 ms | **56 to 67 ms** |

Timing the turned picture alone (a full swipe frame, 178,692 changed pixels, 30 bands): at 180° turning takes
**7.7 ms** and the frame is then limited by the panel (sending a full screen takes about 22 ms, the floor). At any
other angle turning takes **about 26 ms**, the same at 0.5° as at −154° or 90°, so the cost is the sums per pixel
(about 35 CPU cycles each, reading the picture from PSRAM), not cache misses: drawing the band in narrow columns to
keep the cache warm was tried and was slower (29 ms). The next step for slanted angles would be hand-tuned code for
the loop; not worth it yet.

**The cost:** the two bands hold 30 KB of internal RAM all the time. Idle internal RAM is now 71 KB free with a
largest block of 51 KB (was 100 KB and 80 KB upright, but it fell to 79 KB and 59 KB, and lower during each send,
while turned). See the internal RAM budget in section 2.

New console command `turn DEG` holds the picture at an angle, whatever way the board is held, to measure drawing
there (`turn on` or `turn off` ends it).

---

## 2. Goals and budgets

Each goal is a number the `mem`, `perf` and new `assets` console commands can check. "Today" is after the first
fixes (section 1.2); the baseline before them is in section 1.1.

| Budget | Target | Today |
| :--- | :--- | :--- |
| PSRAM free after start-up | **3 MB or more** | 1.63 MB on the board now, 0.75 MB during a swipe (5.76 MB after step 4; 224 KB before it): the art holds 3.6 MB (D59). Economy phase 7: 1.29 MB, **395 KB** during a swipe (D68); since D69 **4.0 MB**, 2.96 MB during a swipe |
| Internal RAM: largest DMA-capable block, with Wi-Fi on | 64 KB or more | 51 KB (the turned picture's bands hold 30 KB since 1.3) |
| Internal RAM: lowest since start-up | 32 KB or more | 36 KB, while start-up builds the pages; 40 KB while Wi-Fi joins, 44 KB during HTTPS (D58) |
| Firmware file | under 3 MB, so two app slots fit for OTA | 2.47 MB (phase 1); 2.60 MB (phase 7). Met |
| Home, idle, only the cat moving | average frame 8 ms or less; under 40,000 changed pixels a frame | 16 ms upright, 20 ms at 180°, 27 ms at other angles; 37,636 px (was 28 ms) |
| Swiping between pages | 30 frames a second or more, no frame over 33 ms | upright 38 to 45 ms; 180° 50 to 53 ms; other angles 56 to 67 ms (was 94 to 145 ms). Phase 7: 36 to 37 ms, one frame of 90 to 100 ms when Home arrives (D68) |
| Opening a page or overlay | first frame within 150 ms, with no wait for the SD card (its art is already loaded) | phase 1: 62 to 140 ms; phase 7: 45 to 126 ms (D68). Met |
| Saving | never holds the LVGL lock for more than 2 ms | 4 to 7 ms, sometimes 25 to 30 ms (NVS); met only once saves move to the storage task (step 5) |
| New economy data in RAM | under 16 KB in total, none of it in internal RAM | |

---

## 3. Art and sounds on the card: the asset pack

### 3.1 One pack file

`tools/make_pack.py` (grown out of today's `png2c.py` and `wav2c.py`) builds **`ASSETS.PAK`**: one file holding
every sprite and sound clip, already in LVGL's own formats (the same I4, RGB565 and ARGB8888 choices as today).
Nothing is decoded when it is loaded; the bytes are read into PSRAM and drawn.

```
header   magic "PETPAK", pack version, the firmware versions it works with, entry count, SHA-256 of the rest
index    one row per asset, sorted by name hash: hash, offset, size, kind (sprite/clip), colour format, width, height
data     each asset aligned to 64 bytes (a PSRAM cache line), so a read lands on whole lines
```

One file means one open handle, no directory searches, no long names, and one checksum. It also updates in one
piece (section 6).

### 3.2 The asset cache

`src/ui/assets.*` (the UI side) with the platform doing the reading:

- `asset_sprite("item_rug_round")` returns an `lv_image_dsc_t*`, or `nullptr` while it is still loading. Pages ask
  for what they need in `create()`, or when what they show changes.
- **A PSRAM budget** (about 2 MB to start, in `balance`-style constants in `src/ui/`) with the least recently
  used assets dropped first. Assets on screen are **pinned** and never dropped.
- **Loading happens on a storage task, never on the LVGL task.** When a page opens, its assets and its neighbours'
  (from `page_list.cpp`, the pages a swipe can reach) are queued, so by the time a swipe starts they are already in
  memory. Home's are preloaded at start-up.
- **Built-in fallback:** a small set stays compiled into the firmware (one cat pose per life stage, the icons, the
  basic beeps, about 300 KB). Without a card, or with a damaged pack, the device runs on these and shows black
  backgrounds (black is free on an AMOLED anyway).
- Console command `assets`: cache use, pinned count, hits and misses, and the slowest loads.

### 3.3 What moves

| | Now | After |
| :--- | :--- | :--- |
| 6 backgrounds (2.5 MB) | firmware → PSRAM at start-up | pack → PSRAM only while their page is on screen or next to it |
| Sound clips (~1 MB) | firmware → PSRAM | pack → PSRAM when played, kept while there is room |
| Cats, icons, items, bosses (1.4 MB) | firmware → PSRAM | pack; the fallback set stays in the firmware |
| All new economy art | would not fit | pack |
| Firmware file | 6.75 MB | about 2.5 MB (*estimate*) |

### 3.4 The simulator works the same way

The simulator reads the same `ASSETS.PAK` from a folder that stands in for the card (`build/sdcard/`), through the
same platform functions, with an optional slow-down so that slow loading shows up on the desktop too. A smoke test
runs once without the folder to check the fallback mode.

---

## 4. The save and history on the card

### 4.1 Files

All in `/sdcard/PET/`, 8.3 names:

| File | Holds |
| :--- | :--- |
| `SAVE.TXT` | the save, as today's text format |
| `SAVE.BAK` | the save before the last one (a quick way back if the newest one is damaged) |
| `BACKUP.TXT` | a save this firmware couldn't read (today's backup slot) |
| `DAYS/202612.TXT` | the history archive, one file a month: each day's log, added once when the day closes |
| `SNAP/1223.TXT` | a copy of the save each day, kept 30 days |
| `SEEN.TXT` | the last release whose changes were seen (the What's new screen) |
| `UPDATE/` | updates waiting to be applied (section 6) |

### 4.2 Writing safely

- Each save is written to `SAVE~.TXT`, flushed, then renamed over `SAVE.TXT` (after the old one becomes `SAVE.BAK`).
  A power cut mid-write leaves the last good save in place. Every file has its own temporary name (its stem with a
  `~`): they used to share `SAVE.NEW`, and a reset in the middle of a save could put the new save in `SAVE.BAK`
  (found by the reset test, D57 in `Decisions_to_review.md`).
- **The write runs on the storage task.** The main loop only turns the game into text (quick) while holding the
  lock, hands the text over and lets go. SD cards sometimes pause for 100 ms or more while writing; the screen
  never waits for that.
- **NVS keeps a mirror** of the newest save while it is under 24 KB. It is used when the card is missing or its
  save is damaged, and it is how the device runs in the reduced mode.

### 4.3 Less history in RAM

**Done** (D66). The save and RAM keep 35 days of `DayLog` (`kKeepDays`, was 60): enough for the 3-week trend, the
boss's 3-week median, and the 30-day personality traits and Never Late trophy. Each day the save forgets is added to
the day archive on the card, `PET/DAYS.TXT`, in the save's own lines, for screens that may want it later (charts, a
CSV export). No screen reads it yet. Lifetime totals (for trophies) are counters in the save, not long lists. On the
board the days are in PSRAM (`pet::day_memory`): they are many small blocks, which would otherwise go to internal
RAM.

---

## 5. RAM rules for game data

These apply to everything new and to the parts of the game the economy touches.

1. **The game lives in PSRAM.** `Game` is a static object in `app.cpp`, so today it sits in internal RAM's `.bss`
   and its allocations follow the 1 KB rule. It moves to PSRAM: `EXT_RAM_BSS_ATTR`, with
   `CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY`.
2. **Fixed-size arrays, not many small allocations.** `state.days` becomes a ring of 35 `DayLog` slots instead of a
   `std::map`; a day's glasses and doses become small fixed arrays with a limit in `balance.hpp`. Each small
   allocation that goes away is internal RAM given back.
3. **Tables live in read-only data:** the reward sources, the catalogue, unlock rules and trophies are `constexpr`
   tables. Owning things is a count per catalogue entry (one byte each), not a list of names.
4. **Events carry no text when they don't need it.** `Earned` carries the source and the amounts; the UI builds the
   words. Today a `std::string` is built for many events even when nothing shows them.
5. **Measured, not guessed:** a `mem` line for the game (bytes in `State`, days kept, tasks) next to LVGL's.

The economy's own data, worked out from the overhaul plan:

| Data | Size |
| :--- | ---: |
| Sources, catalogue, unlock and trophy tables (read-only) | about 12 KB |
| Per-day reward counters: how often and how much each source paid (35 days × 32 sources × 4 bytes) | 4.5 KB |
| Inventory and equipped slots | under 300 bytes |
| Wallet, boss, streak milestones, season progress, lifetime counters, trophies | under 1 KB |

---

## 6. Updates: built for OTA

OTA (updates over Wi-Fi) is a full feature now. The groundwork put every part in place but the download, which
came after (section 6.4), so the download changed only where the files come from.

### 6.1 New partition table

| Partition | Size | For |
| :--- | ---: | :--- |
| `nvs` | 64 KB | same place as today: settings, Wi-Fi networks, the save's mirror |
| `otadata` | 8 KB | which app slot to start |
| `phy_init` | 4 KB | as today |
| `ota_0` | 7.5 MB | app slot A |
| `ota_1` | 7.5 MB | app slot B |

Done: the board has this table (flashed by cable once; the save in `nvs` stayed where it was). The firmware with
all the art built in (7.18 MB) still fits a slot, with 9% free; with the art on the card (`fallback`, 2.18 MB) each
slot has plenty of room to grow. The board runs `fallback` now, from `ota_1`, where its first Wi-Fi update put it.

### 6.2 An update package

`tools/esp32.sh package` builds the firmware and the pack and runs [tools/make_update.py](../tools/make_update.py),
which makes `build/card/UPDATE/` with `MANIFEST.TXT`, `FIRMWARE.BIN` and `ASSETS.PAK`:

```
version 67da251                    the firmware's own version (git describe), read from the .bin
firmware <sha256> 7185936
assets <sha256> 5074952            (optional: without it the pack on the card stays)
save 1                             the newest save version this firmware reads
serial 1766500000                  when it was made (seconds since 1970)
signature <128 hex digits>         the Ed25519 signature of every line above it
```

The reader and the checks are [src/hal/update_package.hpp](../src/hal/update_package.hpp), with unit tests. An update
is offered only if it is **signed with one of your keys** (the master key, on your computer in
`~/.config/tamagotchi/update_signing_key.txt`, or GitHub Actions' key, section 6.4; the firmware holds the public
halves, [src/hal/update_keys.hpp](../src/hal/update_keys.hpp)),
its serial is higher than that of the last update installed (`PET/SERIAL.TXT`), its version differs from the
running one, it can read today's save, and it wasn't rolled back before (then its manifest is `MANIFEST.BAD`). The
signature covers the SHA-256 of each file, so it vouches for the whole package, however it arrived. Signatures are
checked by [src/hal/ed25519.hpp](../src/hal/ed25519.hpp) (plain C++, the same on both platforms, a fraction of a second
on the board).

### 6.3 Applying one

The same steps whatever brought the files:

[src/ui/updates.cpp](../src/ui/updates.cpp), on the storage task:

1. **Check:** the files are complete and their SHA-256 matches.
2. **Protect the save:** copy `PET/SAVE.TXT` to `PET/SNAP/UPDATE.TXT`.
3. **Firmware:** write `FIRMWARE.BIN` to the slot not in use (`esp_ota_begin/write`), 16 KB at a time.
4. **Assets:** the current pack becomes `ASSETS.OLD`, and the new one takes its place.
5. **Start the new one:** `esp_ota_end` checks the firmware and sets it to start next. This is the last step, so a
   failure before it changes nothing (the pack is put back, the firmware given up).
6. **Restart**, after saving the game. The new firmware is on trial: it keeps itself once it has run for 10 seconds.
   If it crashes or restarts before then, the bootloader goes back to the old slot
   (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`); the old firmware then puts `ASSETS.OLD` back and renames the manifest
   `MANIFEST.BAD`.
7. **Clean up:** after the trial, `UPDATE/` and `ASSETS.OLD` are removed. Each update and roll-back is noted in
   `PET/UPDATES.TXT`.

The Update overlay shows each step, and asks first ("Version 67da251 is on the memory card"), never in the middle
of an alarm, an activity or a focus session, and only with 30% battery or on USB power (`kUpdateMinBattery`).
Writing a 7.5 MB firmware took 49–57 s on the board.

### 6.4 How the files arrive

| Way | How |
| :--- | :--- |
| Card reader | Copy the `UPDATE/` folder onto the card. The device finds it at start-up and offers to apply it |
| Wi-Fi, by itself | The device checks its **update server** (`update server URL` on the console, kept on the card as `PET/SERVER.TXT`) 2 minutes after start-up and then once a day (`kUpdateFirstCheckMinutes`, `kUpdateCheckEveryHours`), while on Wi-Fi and at a good time (no alarm, focus session or activity; 30% battery or USB power). Settings > Updates shows the version and how the last check went, and **Check now** checks at once. It fetches the manifest first, and nothing more unless the update could be installed (signed by you, newer); then each file into `UPDATE/` on the card in the background, going on where it stopped after a break or a restart, and checks each against the manifest's SHA-256 ([src/hal/update_download.hpp](../src/hal/update_download.hpp)). The manifest goes on the card last; the device then offers the update exactly as above |
| Wi-Fi, now | `update get URL` on the console fetches from any server once, the same way |
| The server | Any web server that sends the three files: `http://` or `https://` (the board checks the certificate against ESP-IDF's common root certificates), and it follows redirects, as file hosts often send a download on. At home, `tools/esp32.sh serve` serves `build/card/UPDATE` from this computer ([tools/serve_update.py](../tools/serve_update.py)) |

**From GitHub.** Add the version's section to [CHANGELOG.md](../CHANGELOG.md) (the device and GitHub both show it; the
build stops without it). Push a tag: `git tag v1.0.2 && git push origin v1.0.2`. GitHub Actions
([release.yml](../.github/workflows/release.yml)) runs CI on it and builds it, then waits: approve it on the
repository's Actions page and it signs the update with its own key and publishes it. That key is a secret of the
`release` environment, which only a `v*` tag can use. `gh workflow run release.yml --ref v1.0.2` on a tag that is
there already is a rehearsal: everything but publishing.

If GitHub's key may have leaked: delete the secret, make a new key
(`python3 tools/make_update.py --new-key kReleaseKey --key FILE`), and release from this computer (below). Devices
that install that release no longer trust the old key. Then store the new one with
`gh secret set UPDATE_SIGNING_KEY --env release < FILE` and delete the file.

**From this computer.** `tools/esp32.sh release v1.0.0` builds the pushed commit with that version,
signs it with the master key and publishes the three files as a GitHub release ([tools/release.py](../tools/release.py)).
It stops first if there are uncommitted changes, CI hasn't passed on the commit, the version is released already or
the repository isn't public; `--dry-run` only builds and signs. GitHub serves the newest release's files at one
address, so a device is told once: `update server https://github.com/OWNER/REPO/releases/latest/download/`.
GitHub sends each download on to an address of about 1000 characters, which firmware from before
`kHttpRequestBytes` ([board_wifi.cpp](../platform/esp32/main/board_wifi.cpp)) can't ask for: such a device needs one
more update from this computer (`tools/esp32.sh serve`) or by cable first.

Sending an update over the USB cable is not needed: `tools/esp32.sh flash` does that job.

The save format rules (section 5 of the coding rules) matter even more with OTA: an update arrives without a
cable, so a save that can't be read must never be lost. The snapshot taken in step 2 and the rollback cover it.

---

## 7. Drawing rules for the new screens

The economy adds a lot to look at. These rules keep it fast:

1. **The room is drawn once, then shown as one picture.** When the room changes (an item placed, a new wallpaper,
   another room), its background, wallpaper and items are drawn once into one 466 × 466 RGB565 picture in PSRAM.
   Home then draws one picture, the cat and the status line, instead of a stack of overlapping see-through sprites.
   The cat moving redraws only the cat's area. **Not built** (D67): measured on the board, it would save about 2 ms
   on one frame in a few, for 434 KB of PSRAM.
2. **Fur colours by palette, not by recolouring.** Cat sprites are I4: 16 colours in a 64-byte palette. A fur
   colour is a different palette swapped into the loaded sprite, so it costs nothing to draw. LVGL's recolour
   mixes every pixel of every frame and is not used.
3. **Wearables are small I4 overlays** drawn at an anchor in each pose (Overhaul_plan.md, section 11). Only the
   cat's area changes, as today.
4. **Long lists reuse their rows.** The shop's categories can have 30 or more entries. The list makes about 8 row
   widgets and re-fills them as it scrolls, rather than 100 rows each with an image. A category's thumbnails
   (48 × 48 I4, about 1.2 KB each) are loaded together when it opens.
5. **One pop-up per action.** One action can earn from several sources (a task, a quest, Perfect Day). The rewards
   are added into one floating "+35 XP +13 coins +1 star" instead of three on top of each other. Celebrations stay in
   their queue, one at a time. **Done** (D65): the line goes on the action's own pop-up.
6. **Only what changed is redrawn.** The wallet, the quest pips and the boss update with `set_text` and when their
   value changes, never as a whole area each second.
7. **The existing rules still hold:** no scaling or rotating images at run time, no opacity, shadows or gradients
   on large containers (they force LVGL to draw a whole extra layer), and backgrounds 1:1.
8. **Every new screen is checked on the board with `perf`** against the budgets in section 2 before its phase is
   done. Phases 2 to 7 were checked together with the look-only build (D68), which found and fixed a 200 ms
   stall next to Home.

---

## 8. Order of work

| Step | What | Checked by |
| :--- | :--- | :--- |
| **1. Measure** | Done for memory, idle pages, swipes and saves (section 1.1); `mem` shows the largest blocks, `perf` each frame and strip, `save` times a save. The 7.8 KB start-up low of internal RAM was a measuring mistake (ESP-IDF adds up each region at its own lowest): start-up now prints each step's own lowest, and `mem` the lowest since the last `mem`. The real low is 36 KB (D58). Page opening is timed with `open NAME` (D68) | Section 1.1 |
| **1b. Swipe fix** | Done (sections 1.2 and 1.3): the pictures stay in flash, internal strip buffers, one drawing thread; pages hidden under overlays, no restyling at a swipe's start and end, internal bands and a 180° fast path for the turned picture | `perf` during the `swipe` tour |
| **2. Card** | Done in code: the card is mounted at start-up (`board_card.*`, never formatted), the `sd` console command, `hal::CardFolder` for both the board and the simulator (`sim_card/`), with safe writes and unit tests. On the board the card is the 64 GB one, formatted FAT32 (section 9), and mounts at start-up; it reads at 3.64 MB/s (D54) | The `sd` command on the board |
| **3. Asset pack** | Done: `make_pack.py` (`build/card/ASSETS.PAK`, 4.9 MB, 166 sprites and the alarm clip), the pack format (`src/hal/asset_pack.hpp`: a CRC-32 on the index and on each asset instead of one SHA-256, which would mean reading the whole 5 MB at each start), the cache (`src/ui/assets.cpp`) and the storage task, the built-in fallback set; every sprite and clip goes through the cache. No preloading by page: all pages are built at start-up, so every sprite they show is asked for then | The smoke test with the card (two runs) and without it (one run); `assets` on the board |
| **4. Smaller firmware** | Done: `PET_BUILTIN_ART=fallback` builds the board firmware at **2.18 MB** (was 6.75 MB). It is the board's default now that its card holds the pack: the board runs it (2.47 MB with economy phase 1 and the download), installed over Wi-Fi together with its pack | Firmware under 3 MB |
| **5. Save on the card** | Done: `src/save_store.hpp`. The save, the one before it and a snapshot a day on the card, written safely on the storage task; NVS as the mirror; `stored N` picks the newest copy. The day archive and 35 days kept came later (section 4.3, D66), with the days in PSRAM instead of fixed-size day logs; `Game` itself stays where it is (776 bytes) | Unit tests for the store, the smoke test, the board loads its save from the mirror. The power-cut test: `save cut` and 128 resets mid-save on the board lost nothing, after a fix so a reset can't swap the newest save into `SAVE.BAK` (D57) |
| **6. Update pipeline** | Done: the partition table with two app slots (on the board), the package (`tools/esp32.sh package`, `make_update.py`, `update_package.hpp`), applying one from `UPDATE/` with the Update overlay, the 10-second trial and the roll-back. The `update copy` console command tested writing a firmware, keeping it after its trial, and rolling one back, on the board. Updates from the card wait for a FAT32 card on the board | Unit tests for the package; the smoke test applies a damaged and a whole update in the simulator; `update copy` on the board |
| **Then** | The economy overhaul, starting with its phase 0 | |
| **7. OTA** | Done: the device downloads an update over Wi-Fi into `UPDATE/` (section 6.4), from the console or by itself once a day from its update server, over HTTP or HTTPS; only updates signed with your key, and newer than the last, are offered | Unit tests for the download (breaks, resuming, damage); the simulator downloads from `serve_update.py` and applies it; the board downloads its asset pack and the `fallback` firmware and restarts into them |

---

## 9. Formatting the card (once)

On Linux, with the card in a card reader. **Check the device name first:** this erases the card.

```bash
lsblk                                   # find the card, e.g. /dev/sdX
sudo mkfs.vfat -F 32 -s 64 -n PETCARD /dev/sdX1   # FAT32, 32 KB clusters
```

Windows won't offer FAT32 for cards over 32 GB in its own format window; use a tool such as the SD Association's
"SD Card Formatter" set to FAT32, or format it from Linux as above.

---

## 10. Still open

- PSRAM: on phase 7, 4.0 MB free and 2.96 MB at a swipe's lowest since D69, at the 3 MB budget of section 2 (phase 1
  on the board: 1.63 MB, 0.75 MB during a swipe). What holds it is measured (D59, D69). Ways to get more back: PSRAM is a chip of
  8 MB (the 16 MB is the flash), so no setting makes it bigger. Ways to get some back, cheapest first:
  1. **Run the code from flash** (`CONFIG_SPIRAM_FETCH_INSTRUCTIONS` off): about +1.6 MB, the copy of the code that
     start-up puts in PSRAM ("Adding pool of 6528K"). One setting, and it can go to the board over Wi-Fi. The cost
     may be slower drawing, as code that isn't in the cache comes from flash, which is slower than PSRAM: measure
     the frame times with `perf` before and after.
  2. **Keep less art that isn't on screen** (the 2 MB budget in `assets.cpp`): up to +1 MB, more card reads when
     coming back to a page. Nothing on screen changes. **Done** (D69), with the backgrounds of far pages and the
     alarm's recording let go too: +2.7 MB on phase 7.
  3. **Draw the backgrounds from flash:** about +2.6 to 3.6 MB. With the art on the card the firmware is 2.5 MB, so
     the two 7.5 MB app slots could shrink to 4 MB each, leaving about 7 MB of flash for the art. It would be copied
     there from the card when it is installed, and drawn from flash as the built-in art was (it drew no slower:
     `sdkconfig.defaults`). The new partition table needs a cable flash; NVS stays where it is, so the save is kept.
     The most work of the three: for when the art grows.
- Why the same drawing got slower from `f50c289` to `f887e73`. Measured again after step 4.
- Whether the read-only data could go back into PSRAM once the art is out of the firmware (step 4): it would end the
  cache pause during flash writes, at the cost of PSRAM. Measure then.
- The exact asset cache budget, set after step 4, once PSRAM is freed.
