# Decisions to review

Work done while you were away (from the night of 2026-12-23), following
[Storage_and_speed_plan.md](Storage_and_speed_plan.md) and then [Economy/Overhaul_plan.md](Economy/Overhaul_plan.md).
Each decision I had to make on my own is below, with the other choices there were and the one I picked. Anything
can be changed back: every step is its own commit on the branch `groundwork/storage-speed` (nothing is pushed or
merged into `main`).

The board stayed plugged in. I did not change the game on it (no shake, no Good night, no clock change); the save
on the board is untouched unless a step below says so.

## Progress

| Step | State | Commit |
| :--- | :--- | :--- |
| 1b. Swipe fix and the three drawing fixes | done, measured on the board | see `git log` |
| 2. Card | done in code and tested on the simulator; **the board's card is exFAT and needs formatting by you** (see A1) | see `git log` |
| 3. Asset pack and cache | done; tested in the simulator with and without a card; the board runs in built-in mode | see `git log` |
| 4. Smaller firmware | done: 2.18 MB with `PET_BUILTIN_ART=fallback`, the board's default now; the board runs it (A2, D55) | see `git log` |
| 5. Save on the card | done; the board loads its save from NVS (no card yet) and keeps saving there | see `git log` |
| 6. Update pipeline | done; the partition table with two app slots is on the board; writing a firmware, its trial and a roll-back were tested on the board with `update copy`; updates from the card are tested in the simulator (the board's card waits for A1) | see `git log` |
| Economy phase 0: stop the leaks | done, on the board (your game carried on: lv 4, 319 XP, 81 coins) | see `git log` |
| Economy phase 1: the economy core | done, on the board (firmware `b4a6355`; the save loaded unchanged). A copy of the board's save from just before: `board_backups/nvs_before_economy_phase1_2026-12-23.bin` | see `git log` |
| Economy phase 2: new save, new numbers | done and tested in the simulator; **not on the board** (it starts a new game: D23) | see `git log` |
| Economy phase 3: catalogue and gates | done and tested in the simulator; not on the board (it needs phase 2 first: D23) | see `git log` |
| Economy phase 4: recurring sinks | done and tested in the simulator; not on the board (D23) | see `git log` |
| Economy phase 5: challenge | done and tested in the simulator; not on the board (D23) | see `git log` |
| Economy phase 6, part 1: trophies | done and tested in the simulator; not on the board (D23) | see `git log` |
| Economy phase 6, part 2: wearables, fur colours, bond perks | done and tested in the simulator; not on the board (D23). Firmware 0x72a220 bytes: 4 % of the app slot left | see `git log` |
| Economy phase 6, part 3: scenes and upgrades | done and tested in the simulator; not on the board (D23). Firmware 0x730d20 bytes: 4 % left; the scene backgrounds are on the card only, like the wallpapers | see `git log` |
| Economy phase 6, part 4: expedition routes and personality traits | done and tested in the simulator; not on the board (D23). Firmware 0x735ca0 bytes: 4 % of the app slot left | see `git log` |
| Economy phase 7, part 1: the rested bonus and welcome back | done and tested in the simulator; not on the board (D23) | see `git log` |
| Economy phase 7, part 2: seasons | done and tested in the simulator; not on the board (D23). Firmware 0x749e00 bytes: **3 % of the app slot left** (the 24 new pictures are 66 KB when every picture is built in). The `fallback` build (A2) leaves them on the card and frees most of the slot: do A2 before more pictures are added | see `git log` |
| Economy: the rest: the hydration combo, the featured stock, bond 7 and 10, the Elder portrait | done and tested in the simulator; not on the board (D23). D60 to D63. Phase 8 (the reward jar, social gifts) waits, your choice (D64) | see `git log` |
| A1 done by you: the card is FAT32. Card speed: 40 MHz and read() | done, measured on the board (D54) | see `git log` |
| OTA finished: signed updates, HTTPS, daily checks, Settings > Updates | done, on the board (D56): it runs `61cd6a4` (economy phase 1 with this code, branch `board/phase1-ota`), refuses unsigned and older updates, and installed a signed one by itself. Your game carried on: lv 4, 319 XP, 81 coins | see `git log` |
| What holds PSRAM during swipes | done, on the board (D59): a swipe on the dimmed screen took three snapshots, now two; PSRAM's lowest during a swipe is 0.75 MB (was 0.30 MB). The board runs `d3d78dc` (branch `board/phase1-ota`). Your game carried on | see `git log` |
| Leftover checks: the save's power-cut test and internal RAM's low point | done, on the board (D57, D58): 128 resets mid-save lost nothing, and found and fixed a swap of the newest save into `SAVE.BAK`; the 7.8 KB low was a measuring mistake (the real low is 36 KB). The board runs `94542aa` (branch `board/phase1-ota`). Your game carried on: lv 4, 319 XP, 81 coins, bond 78 | see `git log` |
| A2 and 7. Updates over Wi-Fi | done, on the board (D55): it downloaded its asset pack and a `fallback` firmware from this computer over Wi-Fi, installed them, and passed the trial. It runs economy phase 1 still (firmware `b88660c`, branch `board/phase1-ota`); the save is untouched. Your game carried on: lv 4, 319 XP, 81 coins | see `git log` |

## Things only you can do

### A1. Format the microSD card as FAT32 (done)

**Done by you on 2026-12-23.** The board mounts it: 62.5 GB, FAT32. Kept below for the record.

The board's card is still in its factory format: the `sd` console command read it as a 62.5 GB card with one exFAT
partition (type 0x07). ESP-IDF's FAT driver is built without exFAT, so the card doesn't mount and the device runs
without it. I did **not** format it from the device: the plan says the device never formats the card, and I can't
see whether there are files on it you want. To do it: take the card out, follow
[Storage_and_speed_plan.md section 9](Storage_and_speed_plan.md) (FAT32, 32 KB clusters), put it back and run `sd` in the
console to check it mounts and to measure its speed.

Until then everything that uses the card is tested in the simulator (its `sim_card/` folder) and, on the board, in
the no-card mode.

### A3. Art the economy needs

Placeholders or text stand in until these exist: a **star icon** (phase 2: stars are shown as the word for now).
Later phases list theirs here too.

- **Phase 3, the catalogue.** Each is a placeholder now, made by `tools/make_placeholders.py`; a PNG with the same
  name in `assets/sprites/art/` replaces it. All are on the card only (D29).
  - 20 room items, 16 x 16 like today's (rugs 72 x 10), named `item_<key>`: `cushion`, `rug_stripes`,
    `flower_frame`, `wall_shelf`, `yarn_basket`, `cat_tree`, `star_garland`, `aquarium`, `record_player`,
    `rug_moon`, `mirror`, `floor_lamp`, `map_poster`, `trophy_shelf`, `cactus`, `rug_cloud`, `crown_cushion`
    (legendary), `neon_fish` (legendary), `founder_plaque` (founders only), `lantern`.
  - 6 wallpapers, each twice: `view_<key>` is Home's whole background with that wall (224 x 224 art like
    `view_home.png`), and `item_<key>` its 16 x 16 swatch for the shop. Keys: `wall_stripes`, `wall_dots`,
    `wall_wood`, `wall_stars`, `wall_tiles`, `wall_night`. The placeholders recolour the plain wall of
    `art/view_home.png`.
- **Phase 4, the pantry.** Placeholders again, on the card only except the bowl icon:
  - 9 pantry pictures, 16 x 16: `item_food_kibble`, `item_food_fish`, `item_food_feast`, `item_treat_catnip`,
    `item_treat_sardine`, `item_treat_yarn`, `item_boost_tea`, `item_boost_bait`, `item_boost_charm`.
  - `icon_bowl`, next to a hungry cat on Home (built in, like the other icons).
  - The hungry face, `cat_hungry_s0` to `cat_hungry_s4` (round pleading eyes and an open mouth; the placeholder is
    made from `cat_idle_s0` like the other faces). The plan's "food bowl" art for the Cat page isn't needed: the
    pantry there is a button.
- **Phase 5, eight bosses.** Until now the four bosses shared one look (the blob). Each of the eight now asks for its
  own pictures, and shows the blob until they exist (`sprite_picture()` in `widgets.cpp` falls back), so nothing
  breaks without them. Three each, the size of `boss_blob`: `boss_<look>`, `boss_<look>_hurt`, `boss_<look>_beaten`
  for the looks `goblin` (Couch Goblin), `slime` (Snack Slime), `dragon` (Sofa Dragon), `ghost` (Snooze Ghost),
  `gremlin` (Remote Gremlin), `kraken` (Crumb Kraken), `scroller` (Doom Scroller) and `yeti` (Blanket Yeti). I made
  no placeholders for them: 24 more built-in pictures would cost flash, and the blob already works. Boss pictures are
  built into the small firmware (the `boss_` prefix), so drawing them costs about 3 KB each there.
- **Phase 6, wearables and fur colours.** Placeholders from `tools/make_placeholders.py`, on the card only:
  - 12 things to wear, `item_<key>`, drawn on the cat at 2x on Home: `wear_collar`, `wear_bow`, `wear_bandana`,
    `wear_party_hat`, `wear_glasses`, `wear_bell`, `wear_beret`, `wear_sunglasses`, `wear_cape`, `wear_crown`
    (legendary), `wear_elder_scarf`, `founder_scarf`. A hat is drawn with its bottom row on the top of the cat's
    head; glasses centred on the eyes; neck things hang from their top row under the chin. About 12 to 20 art
    pixels wide (the cat's head is about 18).
  - 5 shop swatches for the fur colours, `item_fur_<colour>` (ginger, grey, cream, night, golden). The cat itself
    needs no new art: its pinks are repainted (D44). If the drawn cat gets a pink that isn't its fur, tell me: the
    rule that finds the coat colours may need it left out.
- **Phase 6, scenes and upgrades.** Placeholders again, on the card only:
  - 4 scenes, each twice: `view_<key>` is Home's whole background (224 x 224 art, like `view_home.png`; the room
    items are drawn over it in the usual spots, so leave the wall and the floor where they are), and `item_<key>` a
    16 x 16 swatch for the shop. Keys: `scene_garden`, `scene_bedroom`, `scene_attic`, `scene_castle`.
  - 5 upgrades, 16 x 16 like the room items: `item_plant_leafy`, `item_plant_flowering`, `item_clock_cuckoo`,
    `item_scratch_tower`, `item_fish_bowl_castle`.
- **Phase 6, routes and traits.** Placeholders, on the card only:
  - 4 route maps for the shop, 16 x 13: `item_route_beach`, `item_route_tower`, `item_route_party`,
    `item_route_sky`.
  - 4 trait wearables, drawn on the cat like the others: `item_wear_sweatband` (head), `item_wear_bow_tie` (neck),
    `item_wear_reading_glasses` and `item_wear_goggles` (face).
- **Phase 7, seasons.** Placeholders, on the card only:
  - 12 room items, 16 x 16: `item_snow_globe`, `item_snowflake_garland`, `item_blossom_branch`, `item_tulip_pot`,
    `item_beach_ball`, `item_sun_poster`, `item_shell_frame`, `item_sandcastle`, `item_pumpkin`,
    `item_leaf_garland`, `item_star_lantern`, `item_gift_pile`.
  - 6 wearables: `item_wear_woolly_hat`, `item_wear_flower_crown`, `item_wear_sun_hat`, `item_wear_antlers` (head),
    `item_wear_sailor_collar`, `item_wear_autumn_scarf` (neck).
  - 6 rugs, 72 x 10: `item_rug_snow`, `item_rug_blossom`, `item_rug_sun`, `item_rug_sea`, `item_rug_harvest`,
    `item_rug_starlight`.
  - 6 season bosses, three pictures each like the others (no placeholders: they show the blob): the looks
    `blizzard`, `pollen`, `sunslug`, `crab`, `pumpkin`, `tinsel`.
- **The rest: the Elder portrait.** `item_elder_portrait`, 16 x 17 like the posters, on the left wall: the cat's
  face in a gold frame with a little name plate. A placeholder, on the card only (D63).

### A2. Put the asset pack on the card, then build the board with `fallback` (done)

**Done on 2026-12-23, over Wi-Fi instead of with a card reader** (D55): the board downloaded the update package
(its asset pack and a `fallback` firmware) and installed it. `fallback` is the board's default build now: at this branch's head it is 2.45 MB (67% of the slot free). To put
a later firmware on the board with its pack: `tools/esp32.sh package`, then `tools/esp32.sh serve`, then
`update get <the address it prints>` on the board's console. Kept below for the record.

Once the card is FAT32: copy `build/card/ASSETS.PAK` (made by the desktop build) to the card's root with a card
reader. The `assets` console command then shows the pack. To get the small firmware (2.18 MB, needed for the two OTA
slots of step 6), build with `idf.py -DPET_BUILTIN_ART=fallback build` (or make `fallback` the default in
`platform/esp32/main/CMakeLists.txt`). Without the card the device then shows black backgrounds, the idle cat for
every mood, and beeps for the alarm.

### A5. Optional: a power-cut test with the cable

The automatic test (D57) resets the chip, but the card keeps its power. To test the card itself: run `save cut` in
the console (or just use the device), pull the USB cable at a random moment, plug it back in, and check the game is
as it was. Ten times is plenty. Nothing is at risk: the card keeps the save and the one before it, NVS keeps a
mirror, and `PET/SNAP/` keeps one a day.

### A4. Back up your update signing key, and choose where updates live

- **The key:** `~/.config/tamagotchi/update_signing_key.txt` signs every update (D56). Copy it somewhere safe (a
  password manager, say). If it is lost, a new key can be made, but the next firmware must reach the board by cable.
  Anyone who has it can make updates your device accepts, so never put it in the repository or share it.
- **The server:** the board checks its update server once a day. It is set to this computer for now
  (`update server http://192.168.0.26:8765/`), which answers only while `tools/esp32.sh serve` runs; until then
  Settings > Updates says it couldn't reach it, which does no harm. `update server none` stops the checks. For updates
  from anywhere, publish them on GitHub (D70): put this repository on GitHub, public; install `gh` and run
  `gh auth login`; run `tools/esp32.sh release v1.0.0`; then send the board the `update server` command it prints.

## Decisions

### D1. Committing on a branch

- **Choices:** (a) leave everything uncommitted, as usual; (b) commit each step on a new branch; (c) commit to `main`.
- **Picked: (b)**, branch `groundwork/storage-speed`. Many steps in one night in one uncommitted pile would be hard to
  review or undo; a commit per step can be reverted alone. Nothing is pushed.

### D2. The turned picture's bands: two of 16 rows in internal RAM, kept all the time

- **Choices:** (a) two bands of 24 rows (45 KB, as big as LVGL's strips); (b) two of 16 rows (30 KB); (c) two of 12
  rows (22 KB); (d) allocate the bands only while the picture is turned and free them when it is upright.
- **Picked: (b), kept all the time.** The board sits turned (it showed −154° and 180°), so the bands are in use most
  of the time anyway; allocating and freeing them on each change of angle would fragment internal RAM. 16 rows is
  the middle ground between commands per band and RAM.
- **Cost:** internal RAM's largest block is 51 KB, under the plan's 64 KB budget (it was 59 KB while turned before,
  and less during each send). If Wi-Fi, the SD card or TLS for OTA run short of internal RAM, (c) or (d) are the
  fallbacks.

### D3. Not optimising slanted angles further

- **Choices:** (a) stop at the 180° fast path and the internal bands; (b) hand-write the per-pixel loop for other
  angles (about 26 ms a full frame now, ~35 cycles a pixel).
- **Picked: (a).** Drawing in narrow columns to keep the cache warm was tried and was slower (29 ms vs 26 ms);
  skipping bounds checks made no difference. A real gain needs assembly-level work for a case (slanted angles) that
  only matters while swiping. Recorded in the plan, section 1.3.

### D4. A `turn DEG` console command

- **Choices:** (a) ask you to turn the board for each measurement; (b) add a command that holds the picture at an
  angle.
- **Picked: (b)**, kept as a permanent measuring tool (it changes nothing that is saved; `turn on`/`turn off` end it).

### D5. The card is mounted by our own code, at 20 MHz, after Wi-Fi

- **Choices:** (a) the board package's `bsp_sdcard_mount()`; (b) our own mount (`board_card.cpp`).
- **Picked: (b).** The board package formats a card it can't mount if one menuconfig switch is set; ours never does,
  whatever the settings. Speed: the default 20 MHz (40 MHz "high speed" is an option once the card can be measured).
  It mounts after Wi-Fi starts (internal RAM for Wi-Fi first) and before the game loads.
- **Update, once the card was formatted:** now 40 MHz, and reads use `open()`/`read()` instead of `fread()`. See D54.

### D54. The card runs at 40 MHz and is read with read(), not fread()

Measured on the board with the `sd` command (a 1 MB file in 32 KB pieces; the card is the 64 GB one, FAT32):

| | 20 MHz, fread | 40 MHz, fread | 40 MHz, read() (now) |
| :--- | :--- | :--- | :--- |
| Read | 1.01 MB/s | 1.26 MB/s | **3.64 MB/s** |
| Write | 1.8 MB/s | 2.8 MB/s | 2.8 MB/s |
| A 2 KB read (open, seek, read, close) | 3.3 ms | 2.5 ms | **1.5 ms** |

- **Why fread was slow:** the C library splits a big `fread()` into small reads through its buffer; a plain
  `read()` hands the whole 32 KB to FAT, which reads it straight off the card. Turning the buffer off with
  `setvbuf()` was far worse (0.04 MB/s). Where the bytes land (PSRAM, aligned PSRAM, internal RAM) made no difference.
- **4-bit mode isn't possible on this board:** the ESP32-S3's SD host has 1-, 4- and 8-bit modes, but the board
  wires only CMD, CLK and D0 to the slot (GPIO 1 to 3); GPIO 4 to 9 drive the display and the speaker.
- **Faster than 40 MHz** isn't possible here: an SD card's faster modes (SDR50 and up) need 1.8 V signalling, which
  this slot doesn't have. 40 MHz passed every run (no read or write errors).
- A full-screen background (434 KB) now loads in about 0.12 s instead of 0.43 s.
- `hal::CardFolder::read()` and `read_at()` changed (both platforms); writes still use `fwrite()` (they were already
  fast enough, and the save is small).
- The board runs firmware `b4a6355` with only this change added (its version shows as `b4a6355-dirty`): the game,
  your save and everything else are as they were.

### D55. Updates over Wi-Fi: the device downloads the package onto its card, from this computer

You asked for the asset pack to reach the device the way an OTA update would, wirelessly or by cable.

- **How it travels. Choices:** (a) over the USB cable, with a file-sending protocol on the console; (b) over Wi-Fi,
  from a small server on this computer; (c) a card reader.
- **Picked: (b).** It is the OTA path itself, so nothing written for it is thrown away later. The board already runs
  Wi-Fi (for the clock) and is on the same network as this computer. (a) would be code that only this test needs.
- **Where it goes. Choices:** (a) straight into the spare app slot as it arrives (how `esp_https_ota` works); (b)
  into `UPDATE/` on the card, then applied like an update copied there.
- **Picked: (b)**, as the plan's section 6.4 says. There is one way to apply an update, every file is checked before
  anything changes, and the asset pack, which can only live on the card, travels the same way as the firmware.
- **Trust. Choices:** (a) plain HTTP on the home network, each file checked against the manifest's SHA-256; (b)
  HTTPS with the server's certificate built in; (c) a manifest signed with a key only you hold.
- **Picked: (a) for now.** It catches a file damaged or cut short on the way, which is what can go wrong at home. It
  does not stop someone on your network from serving a firmware of their own. Before the device fetches updates
  from the internet, it needs (b) and (c): that is the "later" part of the OTA feature.
- **Update:** (c) and (b) are done (D56): updates are signed, and the board fetches `https://` too.
- **When it runs. Choices:** (a) from the console (`update get URL`); (b) a button in Settings, with the address
  kept in flash; (c) the device checking a server by itself now and then.
- **Picked: (a) for now.** (c) is the later part of the OTA feature and needs a server to check that isn't this
  computer.
- **Update:** (c) and a Settings row are done (D56).
- **How it fits beside the rest:**
  - **Its own task:** the download runs on a network task started for it (a 6 KB stack in internal RAM, freed when it
    ends). The card is still only used by the storage task: the download gathers 64 KB in PSRAM, then hands it over
    as one storage job. Saves and art loading carry on between the pieces.
  - **Going on after a break:** a broken connection is tried again (5 times a file) from what is on the card. A
    download cut off by a restart goes on next time too: `UPDATE/WANTED.TXT` holds the manifest it belongs to.
  - **Never half an update:** the manifest goes on the card last, so a half-downloaded update is never offered.
  - **Speed:** the radio's power saving is off while it fetches; it naps between beacons otherwise, which makes a
    download several times slower.
- **Tools and commands:**
  - `tools/esp32.sh serve` (or `tools/serve_update.py`) serves `build/card/UPDATE`, sends part of a file when asked
    (HTTP `Range`), and prints the console command to use.
  - On the board's console: `update get URL`, then `update install` (or tap Update). `update` shows the download.
  - In the simulator: `update URL` and `update install` script commands.
- **Firmware size:** the download adds 134 KB (phase 1 with every picture built in: 0x6da600 -> 0x6fc000 bytes). Most
  of it is the HTTP client, its parser, and the TLS code it links (mbedTLS) even for plain HTTP. Switching the
  client's HTTPS support off saved only 2 KB, so it stays on, ready for (b). With the art on the card the slot is 69%
  free, so it costs nothing that matters.
- **On the board** (2026-12-23):
  - **The firmware:** the board must stay on economy phase 1 (D23), so its firmware is built from a branch of its own,
    `board/phase1-ota` (local, not pushed): phase 1 (`b4a6355`), then the code of the card speed change (D54) and of
    this download (`0c20064`), then `fallback` art by default (`b88660c`). This branch has the same code changes.
  - **Flashed by cable once:** `0c20064`, with every picture built in, so the board could download. Your game loaded
    unchanged (lv 4, 319 XP, 81 coins, bond 78). A copy of the board's saved data from just before:
    `board_backups/nvs_before_wifi_update_2026-12-23.bin`.
  - **The update:** `tools/esp32.sh package` on that branch made the package: firmware `b88660c` with `fallback` art
    (2.47 MB) and the phase 1 asset pack (5.07 MB, 166 sprites and the alarm clip). `tools/esp32.sh serve` served it.
  - **Downloaded** with `update get http://192.168.0.26:8765/`: 7.5 MB in 16 s (about 460 KB/s), and 4 s more to
    check both files. The screen kept drawing, and internal RAM was back to where it was once it ended.
  - **Installed** with `update install` (the Update overlay's button does the same): 25 s to check, save, write the
    firmware and put the pack in place. The board restarted into `ota_1`, passed its 10-second trial and kept the new
    firmware; the next start tidied `UPDATE/` away. The game was the same after each restart.
  - **Now:** the board runs `b88660c` from `ota_1`, with its art from the card (167 assets, none damaged; the slowest
    load was a background, 148 ms). The card still reads 3.59 MB/s.
  - **Asking for the same version again** is turned down ("the server has b88660c, the version running").

### D56. OTA finished: signed updates, HTTPS, and the device checking by itself

You asked for the rest of OTA. Four parts, each with its own choices.

**1. Signatures: only you can make an update the device takes**

- **What is signed. Choices:** (a) the firmware itself (ESP-IDF's secure boot); (b) the manifest, whose SHA-256
  lines vouch for each file.
- **Picked: (b).** Secure boot burns keys into the chip's eFuses for good, and a mistake there can stop the board
  starting. A signed manifest covers the firmware and the asset pack alike, and a cable flash always still works.
- **The algorithm. Choices:** (a) ECDSA P-256 through mbedTLS (already in the firmware); (b) Ed25519 in plain C++.
- **Picked: (b).** The same code runs in the simulator and the unit tests, so what the tests check is what the board
  runs (mbedTLS isn't in the desktop build). Ed25519 keys and signatures are short (32 and 64 bytes), and it is
  hard to get wrong. It is a port of TweetNaCl (public domain), checked against RFC 8032's test vectors and against
  Python's `cryptography` library: the same keys and the same signatures, byte for byte.
- **The key.** Made with `tools/make_update.py --new-key` on this computer: the private half is in
  `~/.config/tamagotchi/update_signing_key.txt` (only you can read it; never in the repository), the public half in
  `src/hal/update_keys.hpp`. Every package `tools/esp32.sh package` makes is signed with it. **Back it up** (A4):
  without it, the next firmware can only reach the board by cable.
- **Old updates. Choices:** (a) any signed update; (b) only one newer than the last installed.
- **Picked: (b).** Each manifest has a serial (the time it was made), and the card keeps the last one installed
  (`PET/SERIAL.TXT`). Otherwise an old signed update, say one with a bug since fixed, could be served again to undo
  a newer one. Going back on purpose still works: package the older code again, and it gets a new serial.
- **Updates on the card** need the signature too: one rule whatever brought the files.
- **Tests.** The desktop builds also trust a test key (`tests/update_test_key.txt`, private half and all), so the
  tests and the smoke test can sign their own updates. The board's firmware is built without it.

**2. HTTPS**

- **Choices:** (a) HTTP only, since the signature already protects the files; (b) HTTPS too.
- **Picked: (b).** Most file hosts serve only HTTPS, and send a download on to another address. The board checks the
  server's certificate against ESP-IDF's bundle of about 40 common root certificates (the full bundle is larger and
  adds hardly any hosts), and follows up to 5 redirects. mbedTLS's buffers, about 40 KB during a handshake, are in
  PSRAM, so internal RAM stays for the display. The network task's stack grew from 6 to 8 KB for the handshake,
  still only while a download runs.
- **The simulator** fetches `http://` only: HTTPS there would need OpenSSL in the desktop build, for nothing the
  board doesn't already test.

**3. Checking by itself**

- **Where the server address lives. Choices:** (a) built into the firmware; (b) in flash (NVS); (c) on the card,
  `PET/SERVER.TXT`.
- **Picked: (c).** It is the same code on both platforms. You can change it without a new firmware: with a card
  reader, or `update server URL` on the console. Updates need the card anyway. With no address the device never
  checks.
- **How often. Choices:** (a) at each start only; (b) once a day, and 2 minutes after start-up; (c) every hour.
- **Picked: (b)** (`kUpdateCheckEveryHours`, `kUpdateFirstCheckMinutes` in balance.hpp). The 2 minutes let Wi-Fi
  connect and the clock be set first. A check is one small file; a download only happens when there is something
  new. It checks only at a good time, as for installing: no alarm, focus session or activity, and 30% battery or
  USB power.
- **What happens then:** the download runs in the background, and the update is offered as soon as it is on the
  card. Nothing is installed without your tap (or `update install`).

**4. Settings > Updates**

- A row under Wi-Fi: **Check now** (or **Install** once an update is ready), and under it the version running and
  how the last check went: "Up to date, checked at 14:32", "Downloading the update: 40%", or what went wrong.
- **Choices for setting the server:** (a) typed on the device; (b) from the console or the card.
- **Picked: (b).** Typing an address on the round screen's keyboard is slow, and it is set once. Without an address
  the row shows only "No update server set".

**Size:** with all four parts the board's firmware is 2.48 MB (67% of the slot free); HTTPS added 30 KB.

**On the board** (2026-12-23), firmware `61cd6a4` (branch `board/phase1-ota`: economy phase 1 with this code):

- **Your key only:** the firmware holds your public key and not the test key (checked in the `.bin`).
- **Getting there:** the board's old firmware (`b88660c`) downloaded and installed it over Wi-Fi, as before.
- **An altered manifest** (its version changed after signing) was refused before anything else was fetched:
  "61cd6a5 isn't signed with your key".
- **HTTPS:** `update get https://example.com/` reached the server and checked its certificate in 1.5 s; it answered
  404, as it has no update.
- **The server check:** `update server http://192.168.0.26:8765/`, then `update check`: "Up to date".
- **A signed update installed by the new firmware itself:** the same code under the test name `61cd6a4-y` was found
  by `update check`, downloaded (2.5 MB in 8 s), installed, and kept after its trial.
- **An old update can't come back:** serving the earlier `61cd6a4` package (signed, but older than `61cd6a4-y`) was
  refused: "61cd6a4 is older than the last update installed". The same code packaged again (a new serial) installed
  and passed its trial, which is how going back on purpose works.
- **Now:** the board runs `61cd6a4` from `ota_0`, its update server is this computer
  (`http://192.168.0.26:8765/`), and your game is as it was (lv 4, 319 XP, 81 coins, bond 78). The server isn't
  running now, so the daily check will say it can't reach it until `tools/esp32.sh serve` runs (A4).

### D57. The save's power-cut test: 128 resets in the middle of saving

You asked for the leftover groundwork checks. This is the first: does a cut in the middle of a save lose anything?

- **How to cut. Choices:** (a) you pull the USB cable at random moments (the board has no battery, so that is a
  true power cut); (b) I reset the chip over USB at random moments; (c) the power chip's own off switch (the board
  then needs its PWR button pressed to come back).
- **Picked: (b)**, so it could run unattended, as many times as needed. A chip reset stops the firmware at any
  point, which tests the order of our writes and FAT's. It doesn't cut the card's own power, so it doesn't test what
  the card itself does when the power goes mid-write. That test needs your hands (A5, optional).
- **The test.** A new console command, `save cut`, saves the game again and again, each save as soon as the last is
  stored, and prints "stored N" once save N is on the card and in the mirror. A script reset the board 0.3 to 4 s
  after starting it, then after each start checked three things: the save loaded is N or the one after it, nothing
  was refused or started over, and the game is the same (lv 4, 319 XP, 81 coins, bond 78).
- **Run 1, 60 resets (firmware `82157ef`):** no save that had been stored was ever lost, and the game never
  changed. **But 7 times the newest save came back as `SAVE.BAK`**, the slot for the one before. The cause: every
  safe write goes first to a temporary file, named by swapping the extension for `.NEW`. `SAVE.TXT` and `SAVE.BAK`
  both got `SAVE.NEW`. A reset after the old `SAVE.BAK` was removed, and before `SAVE.TXT` became the new `SAVE.BAK`,
  left a complete `SAVE.NEW`. At the next start, reading `SAVE.BAK` took it as its own unfinished write. Loading
  picks the highest number, so the newest save was still the one used, but the two files were swapped.
- **The fix. Choices:** (a) leave it, as the highest number wins anyway; (b) rename `SAVE.BAK` to a name with
  another stem; (c) give every file its own temporary name.
- **Picked: (c).** The temporary name is the stem with a `~` after it (`SAVE~.TXT`, `SAVE~.BAK`). FAT allows `~`
  and our own names never have one, so it can't be mistaken for any file. With (b) the next pair of files sharing a
  stem would hit the same trap. Removing a file now also removes its unfinished write, so a later read can't bring
  that back in its place. The start-up line now says what each copy held ("saves found: the card 2006, the card's
  older save 2005, the device's mirror 2006").
- **Run 2, 68 resets (firmware `ac1dd24` and `94542aa`):** no stored save lost, the game never changed, and
  `SAVE.BAK` never won again. 25 times the save in flight when the reset came was kept as well. The USB console
  sometimes loses a line just after a reset; the script allowed for that and checked the game on those starts.
- **Left behind:** the card still has a `PET/SAVE.NEW` from run 1. The new code never reads it; delete it with a
  card reader if you like.
- **Wear:** the tests made about 3,500 saves. Spread over NVS's 64 KB that is about 100 erases of each sector, of
  the 100,000 the flash allows. The card wear is too small to matter.

### D58. Internal RAM's "7.8 KB low at start-up" was a measuring mistake: the real low is 36 KB

The second leftover check: what takes internal RAM down to 7.8 KB at start-up?

- **What I found.** Nothing does. Start-up now prints internal RAM after each of its steps, with the lowest it went
  during that step. Every step's lowest is within 1 KB of what is free after it, and the lowest of all is 36 KB,
  while the game's pages are built. The 7.8 KB came from how ESP-IDF counts "lowest since start-up": it adds up each
  region of internal RAM at its own lowest, whenever that was. Before our code starts, something in start-up fills
  one region for a moment (about 127 KB) and lets it go. That region's lowest stays near zero for good, so the total
  kept falling as the other regions filled, down to 7.8 KB, while 36 KB or more was really free. Every start gave
  the same figures to the KB, which is what showed it.
- **What uses that 127 KB before our code** isn't known. It is over before `app_main`, so it can't run into anything
  of ours.
- **Measured on the board** (`94542aa`, the lowest within each stretch; the region-sum caveat applies a little here
  too, so the true lows are, if anything, higher):

  | While | Internal RAM, lowest |
  | :--- | ---: |
  | Start-up: building the game's pages | 36 KB |
  | Wi-Fi joining, the clock being set | 40 KB |
  | An update check, then an HTTPS fetch | 44 KB |
  | A tour of swipes | 56 KB |
  | A save (card and NVS) | 56 KB |
  | Idle on Home | 57 KB free |

  All are above the plan's budget of 32 KB, so nothing needs changing.
- **What changed. Choices for `mem`:** (a) keep "lowest since start-up"; (b) "lowest since the last `mem`".
- **Picked: (b).** The old figure was always the same misleading 7.8 KB. Now `mem`, an action, then `mem` again
  measures just that action. Start-up prints its steps as one line.
- **Seen on the way:** PSRAM has 1.63 MB free on the board, and a swipe took it down to 0.30 MB. Looked into in
  D59: the swipe took three snapshots instead of two, now fixed (0.75 MB at a swipe's lowest).

### D59. What holds PSRAM: a swipe took a third snapshot, and the art holds most of the rest

You asked what holds PSRAM during swipes (D58 saw it drop to 0.30 MB free).

- **Measured** with a new line in `mem`: LVGL's memory now and its most since the last `mem`, and the art in memory.
  For the swipes alone, `freeze()` logged each snapshot in a test build.
- **A swipe took three 434 KB snapshots, not two.** While the screen is dimmed, the burn-in shift moves the whole
  page row up to 3 pixels. The swipe code counted a page as on screen if any of it reached into the screen's square,
  so the page above or below the current one (Cat, Shop, Plan) counted too, by those 3 pixels, though the tileview
  clips them and nothing of them is drawn. LVGL's memory went from 232 KB to 1,536 KB: three snapshots. Shifted
  sideways as well, it could have been four (1.7 MB), more than PSRAM had free, and a page would have been drawn
  live, slowly.
- **How often it happened:** only while the screen is dimmed. A finger wakes the screen first, and waking puts the
  shift back to the centre at once (`set_screen` calls `update()`), so your own swipes took two. The console's
  `swipe`, and so every swipe measurement, ran on the dimmed screen.
- **Fixed:** a page is on screen only if it shows inside the tileview. Now two snapshots (LVGL's most: 1,099 KB),
  and PSRAM's lowest during a swipe is **0.75 MB** (was 0.30 MB).
- **What holds PSRAM at idle** (6.5 MB heap; the firmware's code takes the rest of the 8 MB):

  | What | KB |
  | :--- | ---: |
  | Art on screen: 10 pictures, about six of them full-screen page backgrounds (434 KB each) | 2,597 |
  | Art not on screen, kept for reuse (up to the 2 MB budget in `assets.cpp`) | 1,016 |
  | The turned picture: a whole screen, for turning the display | 434 |
  | LVGL: widgets, styles, the image cache | 232 |
  | The board package's strip buffers, unused (it has no call to free them) | 91 |
  | Smaller pieces: Wi-Fi buffers, the game, the sound (not itemised) | ~520 |
  | **Free** | **1,634** |

- **Not changed, for you to choose if PSRAM is wanted:** (a) leave it: 0.75 MB is left at a swipe's lowest;
  (b) keep less art that isn't on screen (the budget to 1 MB frees up to 1 MB; more card reads when coming back to
  a page); (c) keep the backgrounds of only the current page and its neighbours (frees about 1.3 MB; a background
  takes about 150 ms to read from the card, so a page further away would open without it for a moment).
  **Recommended: (a) for now**, then (b) if something new needs PSRAM: it is one number and nothing shows.
- **More ways, asked about later:** PSRAM is an 8 MB chip and can't be made bigger (the 16 MB is the flash). Running
  the code from flash would free about 1.6 MB, and drawing the backgrounds from a flash partition about 2.6 to
  3.6 MB, which needs a new partition table, flashed by cable. Written up in the Storage plan, section 10. Nothing
  changed.

### D6. One file API for both platforms: `hal::CardFolder`

- **Choices:** (a) separate file functions in each platform; (b) one shared class over the C library's file
  functions, which work the same on the desktop and on ESP-IDF's FAT.
- **Picked: (b)**, so the unit tests cover the board's code too. Safe writes go through a `.NEW` file (8.3 names
  can't hold `SAVE.TXT.NEW`).

### D7. Built-in art first, the pack second

- **Choices:** (a) the pack first (its sprites sit in PSRAM, faster to draw than flash), built-in only without a card;
  (b) built-in first, the pack only for what isn't built in.
- **Picked: (b).** Built-in art is there at once, with no loading and no change on a firmware that has it all (the
  board tonight). With `fallback` firmware almost everything comes from the pack anyway.

### D8. No preloading by page; the cache keeps what images show

- **Choices:** (a) as in the plan, queue each page's and its neighbours' assets when it opens; (b) load each sprite
  when an image first asks for it, keep it while any image shows it, drop the others past a 2 MB budget.
- **Picked: (b).** Every page and overlay is created at start-up, so every sprite they show is asked for then and
  stays: there is nothing left to preload. (a) is worth doing if pages ever become created on demand.

### D9. CRC-32 per asset instead of a SHA-256 of the whole pack

- **Choices:** (a) SHA-256 of the whole pack in its header, checked at start-up; (b) a CRC-32 of the index, checked
  at start-up, and one per asset, checked when it is loaded.
- **Picked: (b).** Checking a 5 MB file at every start would take seconds from an SD card. The SHA-256 belongs to the
  update manifest (step 6), checked once when an update is applied.

### D10. Without a card: black backgrounds, the idle cat, beeps for the alarm

- **Choices for what stays built in with `fallback`:** (a) the plan's "about 300 KB": icons, items, bosses, one cat
  pose per stage; (b) the same plus the alarm clip (1 MB); (c) the backgrounds too (2.5 MB).
- **Picked: (a)**, 208 KB. (b) would push the firmware to 3.2 MB, over the 3 MB budget; the alarm still rings with
  beeps. A cat mood that isn't built in shows the idle pose of the same stage instead of nothing.

### D11. The storage task's stack is in internal RAM

- **Choices:** (a) 4 KB of internal RAM; (b) in PSRAM, saving it.
- **Picked: (a).** A task whose stack is in PSRAM must not write flash (the caches are off then), and the storage task
  will write the NVS mirror of the save (step 5). Step 6 raised it to **5 KB**: writing a firmware left only 1.3 KB
  of 4 KB unused (2.3 KB of 5 KB now). It costs about 7 KB: internal RAM free 65.6 KB, largest block
  45 KB (the budget says 64 KB; Wi-Fi's own blocks are small, and nothing has failed).

### D12. Telling the newest save: a `stored N` line at its end

- **Choices:** (a) always trust the card's save; (b) compare file dates; (c) number every save in the save itself.
- **Picked: (c).** (a) loses days if the card was out while the device ran on its NVS mirror; (b) needs a clock on
  the card's files the board doesn't set. The game's parser already skips keys it doesn't know, so the extra last
  line needs no change to the game's format and older firmware reads these saves too. A save without the line (all
  saves before tonight) counts as 0.
- Before flashing this, I copied the board's whole NVS partition (the save, Wi-Fi, settings) to
  `board_backups/nvs_before_card_save_2026-12-23.bin` (git ignores the folder). To put it back:
  `python -m esptool --port /dev/ttyACM0 write_flash 0x9000 board_backups/nvs_before_card_save_2026-12-23.bin`.

### D13. Saving is now on the storage task

- `app_save_now()` only turns the game into text and queues it; the card and NVS writes happen on the storage task,
  in order. The LVGL lock is no longer held for the 4–30 ms of an NVS write. The backup slot (rare) is still written
  straight away, to both the card and NVS.

### D14. Leaving the day archive, 35 days in RAM and fixed-size day logs for the economy's phase 0

- **Choices:** (a) do them now, as step 5 of the plan says; (b) do them with the economy overhaul's new state.
- **Picked: (b).** They change what is saved and how days are kept, and the economy's phase 0 redesigns the same
  state (with its fresh start). Doing it twice would mean two save conversions. `Game` in PSRAM is dropped: it is
  776 bytes. **Done later** (D66), after the economy had been built without them.

### D15. Updates: the version is the git commit, and the manifest is simpler than the plan's

- **Choices for the version:** (a) a date version such as `2027.01.1`, set by hand for each release; (b) what
  ESP-IDF puts in the firmware already: `git describe`, e.g. `67da251`, with `-dirty` for uncommitted changes.
- **Picked: (b)**, read from the firmware itself by `tools/make_update.py`, so the manifest and the firmware can't
  disagree. Any version other than the running one is offered (newer or older: going back is allowed on purpose).
  Setting `PROJECT_VER` in `platform/esp32/CMakeLists.txt` switches to (a) later without changing anything else.
- **The manifest** (`UPDATE/MANIFEST.TXT`) has `version`, `firmware <sha256> <bytes>`, `assets <sha256> <bytes>`
  (optional) and `save N`. The plan's `needs_firmware` for the pack is left out: the firmware checks the pack's own
  format number when it opens it. `save N` is the newest save version the new firmware reads; an update that can't
  read today's save is never offered.

### D16. What happens when a step fails, and the order of the steps

- The firmware is written first but made the one to start **last**, after the asset pack is in place. If anything
  fails before that, the firmware being written is given up (`firmware_abort()`), the pack is put back, and "Nothing
  was changed" is true. A failed update can be tried again from the same screen.
- After a roll-back the device remembers the failed version until another firmware is written over it. Only the
  update with **that** version is renamed `MANIFEST.BAD`, so a later, different update on the card is still offered.
  The same version won't be offered again: rename `MANIFEST.BAD` back to retry it.

### D17. `tools/esp32.sh package` now, `tools/esp32.sh update` over USB later

- **Choices:** (a) a command that streams the update over the USB cable into the card (the plan's `esp32.sh update`);
  (b) only a command that makes the package, copied to the card with a card reader.
- **Picked: (b) for now.** Over USB, `tools/esp32.sh flash` already does the job faster and the board's card can't
  mount yet (A1). (a) would need a file-transfer protocol on the console; the Wi-Fi download (the OTA feature) will
  need the same "write into `UPDATE/` in pieces" code, so it is better written once, then.
- **Update:** the Wi-Fi download is written now (D55), so an update needs neither a card reader nor a cable.

### D18. A test command, `update copy`

- Writing a firmware, the 10-second trial and the roll-back could only be tested on the board with a card holding a
  package. `update copy` copies the running firmware into the other slot through the same steps (it saves the game
  first) and restarts into it. Results: 7.5 MB written in 49–57 s; the copy passed its trial and was kept; a second
  copy, reset during its trial, was rolled back and `update` reported the failed version. The game was the same
  after each restart (lv 4, xp 319, coins 81, bond 78). The board now runs from `ota_0` again.

### D19. The board's firmware is close to the slot size while it keeps all the art

- The firmware with every picture built in is 7.18 MB of the 7.5 MB slot (9% free). It still fits, but a few more
  sprites would not. Building with `fallback` (2.18 MB, A2) needs the card first. If the art grows before then, the
  options are (a) A1 + A2 (recommended), or (b) a larger slot (the flash has 16 MB, so two slots can't grow much).
- **Update:** done by (a). The board runs `fallback` (D55), and it is the default build now, so the slot has room.

### D20. `kUpdateMinBattery = 30`

- An update is offered only with 30% battery or more, or on USB power. Writing 7 MB takes about a minute; 30% leaves
  a wide margin. The number is in `balance.hpp` and in `Documentation/Decisions.md`.

## Economy overhaul, phase 0: stop the leaks

### D21. How the four broken rules are fixed in today's game

- **Undo takes back levels.** Levels stay as they are saved today (`level` and the XP into it), and an undo that
  takes the XP below 0 goes down a level and takes back that level's bonus coins. The plan's `xp_total` is for the
  new save (phase 2); this gives the same result without changing what is saved.
- **Coins can go below 0** after an undo (shown red in the Shop, which then sells nothing until they are earned
  back). Other choices were (a) keep clamping at 0 (the exploit stays) or (b) refuse the undo when the coins are
  spent (then a mistaken tap can't be undone).
- **Quests and Perfect Day are checked again after every undo** (water, vitamins, tasks). Perfect Day's coins (the
  day's coins again) are now saved on the day's line (`perfect_coins`, added at the end of the line as section 5 of
  the coding rules allows), so exactly that is taken back. A Perfect Day from before this change can't be taken
  back (old saves have 0 there). One side effect, accepted: a task added after a Perfect Day, then any undo that day,
  takes the Perfect Day back until that task is done too (then it comes back).
- **Kept after an undo:** the gifts (at most 1 a day already, so not worth farming; the plan's "presents in the
  morning" in phase 2 removes the question) and a beaten boss (once a week).
- **Task cap: 8 a day** (`kTaskRewardsPerDay`), as the plan's table says.
- **Empty list:** the tasks goal needs at least one task for the day (or one with no date done that day), all done.
  Days with no tasks now count 3 goals at most, so the streak needs the other three. Past days are judged the same
  way in the week's report card.

## Economy overhaul, phase 1: the economy core

### D22. How the core fits into today's save

- **The wallet keeps all the XP** (`Wallet::xp_total`) and the level is worked out from it, as the plan says. The
  save still writes the `progress` line as before (XP into the level, the level, coins, bond), worked out from the
  wallet, so the save's meaning doesn't change, older firmware still reads it, and no save version is needed.
- **Stars** have a `stars N` line (0 until phase 2 pays any).
- **The day's counts** are a new line per day, `earned DAY glass 8 8 task 3 9 ...` (times and coins, by the
  source's name, only the sources that paid). Names, not numbers, so sources can be added or reordered. In RAM they
  are two fixed arrays per day (84 bytes; 60 days kept = 5 KB, in PSRAM on the board).
- **The numbers stay in their `kReward...` constants**, and `kSources` lists them with their keys and caps. Other
  choice: write the numbers straight into the table (the plan's sketch). Keeping the constants means the UI's
  "+20 XP +8 coins" texts and the tests keep their names; phase 2 can fold them in when it changes the numbers.
- **Water's caps stay in water.cpp** (the goal and goal + 4, by glass number): the goal can change during a day, so
  a count can't hold it. The table's cap column is 0 there, with a comment.
- **A skipped focus round** takes back the bonuses it held as one amount (they can't be split into rounds and
  tasks from what is saved), so the day's `focus_round` coins can show less than it paid. Only the breakdown is
  affected; the wallet is exact.
- `rewards.cpp` became `boss.cpp` (the boss only); the economy is `features/economy.cpp`.
- **The `Earned` event** is emitted but not shown yet; the one pop-up per action ("+35 XP +13 coins +1 star") is the
  plan's UI work for phase 2.
- **The simulator's targets are today's numbers** (596 / 500 / 331 / 90 coins a day for Max / Steady / Light /
  Casual: the refactor changed nothing). Phase 2 replaces them with the plan's section 7 targets.

## Economy overhaul, phase 2: new save, new numbers

### D23. Phase 2 is built and tested, but **not flashed to the board**

- It starts a new game (your cat, its history, levels and room go; the settings stay), and that is your call to
  make when you are there to see it. The board runs phase 1 (`b4a6355`), with your game.
- To put it on the board: `tools/esp32.sh flash` from this branch. The first start prints
  `[app] a save from before the fresh start: kept it as the backup, and a new game with its settings`. The old game
  stays in the backup slot (on the card's `PET/BACKUP.TXT` once the card works, and in flash); flashing older
  firmware and running `restore` would bring it back.
- **Choices:** (a) flash now (the plan's next step); (b) wait for you. **Picked: (b).**

### D24. Phase 2 details I decided

- **Gifts once everything is owned:** the plan says they should hold consumables, then a treat; those come with the
  pantry (phase 4). Until then **no more gifts are found** once every item is owned (other choices: keep the 60
  coins, which is the inflation the plan removes; or give a star, which isn't a big win). A gift found before
  everything was bought holds "a ball of string" (nothing).
- **Souvenirs once all six are found:** the plan's new routes are phase 6. Until then the treasure brings no
  souvenir and no coins (they were 10 coins).
- **Presents in the morning** are rolled when the day ends (04:00, or when the device next wakes after it) instead
  of when the quest is done. The morning card doesn't mention them yet; the present is on Home's floor.
- **Stars are shown as text** ("15 stars" on Progress and in the Shop). The plan's star icon is art that doesn't
  exist yet: added to "Things only you can do" (A3).
- **One pop-up per action** ("+35 XP +13 coins +1 star", plan 9.7) wasn't done in phase 2: done later (D65).
- **The founder items** (scarf, plaque) are catalogue entries (phase 3): the save marks the game `founder 1`, and
  phase 3 gives them.
- **Restoring a version 1 backup** is refused ("can't read the backup"), so `restore` can't swap the old game back
  in by mistake; it would only start over again.
- **What "settings" means for the fresh start:** goals, vitamins and their times, reminder times, the alarm (on/off,
  time, days), sound and volumes, brightness, screen turning, the expedition length, the focus-session settings and
  the plan's pace. Not kept: weights and the plan, tasks, streaks, days, the economy, the room, souvenirs and bests.
- **The simulator's targets:** Steady must be in the plan's 130–170 coins a day (it is 140). Max (168), Light (99)
  and Casual (40) are below the plan's ranges until phase 5 adds clear-the-list, the streak chest, on-time bonuses
  and the weekly challenge; their check ranges sit around today's values until then. Levels after 180 days already
  match the plan: 43 / 38 / 32 / 22 (plan: ~42 / ~38 / ~32 / ~22). Stars a week: 11.4 / 11.3 / 11.2 / 4.1 (plan:
  16 / 14 / 10 / 4, again with phase 5's sources).
- `tests/saves/v2_full.txt` was written by the game code (9 days of a steady player, with the alarm, a target-date
  plan and a paused activity), as the save rules ask for a new version.

## Economy overhaul, phase 3: catalogue and gates

### D25. What the first catalogue holds, and its tabs

- **38 entries** (the plan said about 40): today's 12 room items (same keys and order), 20 new room items, 6
  wallpapers. Of those, 5 legendary items are never sold (gifts and boss loot only: the 3 old ones, a crown cushion
  and a neon fish) and the founder's plaque goes only to founders' cats (given when the fresh start begins).
- **Every level from 2 to 30 unlocks something** (`kLevelsThatUnlock`; a test checks it). Prices rise from 80 coins
  (level 1) to 1,100 (level 30). Four rare entries also cost 5 stars (cat tree, aquarium, record player, cloud
  rug), and the night-sky wallpaper costs 30 stars and no coins.
- **Gates other than levels**, one of each so every gate is used: aquarium (bond 5), trophy shelf (5 bosses
  beaten), cloud rug (adult cat), night sky (a 30-day best streak).
- **Shop tabs: Room and Walls.** The plan names Room, Cat, Pantry, Device and Stars. Only room items and wallpapers
  exist yet; the Pantry and Cat tabs come with phases 4 and 6. Other choice: one Room tab holding both (fewer taps,
  but 38 rows). **Picked: two tabs.**
- **Not done in phase 3** (they need things from later phases): the rotating "featured" stock (5.3), item upgrades
  (phase 6), the founder's scarf (a wearable: phase 6), separate `thumb_` pictures (the shop shows the `item_`
  picture), and Progress showing several next unlocks (it shows the next one, as before).

### D26. Gifts and boss loot never jump a gate

The simulator showed a problem the plan didn't cover: with 38 entries, a Perfect Day's present each morning gave
away **every entry by day 25** (a level-30 item at level 8), so the shop and its gates meant nothing.

- **Choices:** (a) gifts hold anything not owned, as before; (b) gifts only hold what could be bought now (gate
  met) or what is never sold, and the gift's rolled rarity must match, otherwise it is a toy; (c) fewer gifts.
  **Picked: (b)**, for gifts and boss loot alike. Legendary items stay rare (5 % of gifts), instead of all coming
  in the first week once the common ones run out.
- Result (180 days): Steady owns everything on day 109, buying 16 entries and being given the rest; Max day 85,
  Light day 150; Casual owns 28 of 38. Phase 4 adds consumables to the gifts, which will make items rarer in them.

### D27. The catalogue in the save

- New lines `own KEY N`, `place SPOT KEY` and `wallpaper KEY`, by key, as the plan says. An unknown key is skipped.
- **The old `room` line is still written** (the first 32 entries as bits, the spots by number). Other choice: stop
  writing it. **Picked: keep it**, because an update that rolls back (step 6) runs older firmware on this save,
  and that firmware only reads the `room` line. This firmware reads the `room` line only when a save has no `own`
  or `place` lines. So the first 32 entries keep their place in `kCatalog` (a comment says so).
- No new save version: only lines were added (Coding_standards 5.2).

### D28. The shop pages through 4 reused rows instead of scrolling

The plan says "a scrolling list ... built from about 8 reused rows". A scrolling list that reuses its rows needs
LVGL scroll tracking; paging is simpler and as cheap. **Picked:** 4 rows made once, and arrows at the bottom
("1 / 8"). The widgets are the same whatever the catalogue's size (before, one row per item: 12 rows).

### D29. New catalogue art is on the card only

`tools/png2c.py` builds in only the first 12 room items' pictures (as before); every new `item_` and `view_wall_`
picture is in the asset pack only, so the firmware's built-in art stays at 208 KB (it would have been 280 KB). The
plan says "adding an item never makes the firmware bigger". Without a card, a new item shows no picture. Each
wallpaper is a whole screen-sized background (434 KB in the pack), so `view_wall_` pictures are never built in, not
even in the board's build with all the art (`CARD_ONLY` in `tools/png2c.py`): six of them overflowed the 7.5 MB app
slot. Until the card works (A1, A2), a wallpaper bought on the board would show Home's plain background.

## Economy overhaul, phase 4: recurring sinks

### D30. How the pantry works

- **The cat eats by itself** at the first tick from 07:00 (`kMealMinute`): one kibble from the pantry. "The first
  wake" in the plan became "the first tick", which on the device is the first second it is awake from 07:00.
- **Hungry** is a face (`Mood::Hungry`, after the ignored-reminder faces) and -15 on the mood stat, until it eats.
  Buying kibble feeds it at the next tick. Kittens and away days need no food. A cat starts with 7 kibble, and so
  does a save from before the pantry (a `pantry` line marks it was given), so nobody's cat is hungry the moment
  this firmware starts.
- **Kibble is never in gifts** (the plan says gifts hold consumables): when it was, presents fed the cat and food
  cost 29 coins a week; without it, 58 (the plan aimed at 60-100). Other choice: kibble in gifts and a higher price.
  **Picked: kibble out**, so the upkeep is always paid for.
- **Treats:** "ball of yarn (+1 bond level's worth of pets today)" became +10 bond (a whole day of pets). Catnip +5
  bond, sardine +10 mood today. The plan's catnip "play animation" is not done (art).
- **Using things lives in the Shop:** a pantry row has a Use button once you hold one. The Cat page has a pantry
  button ("Pantry: 6 meals", red when 2 or fewer or empty) that opens the Shop on its Pantry tab. Other choice: a
  pantry overlay on the Cat page. **Picked: the Shop**, to keep one list of rows.

### D31. What can be undone

Buying anything in the shop can be undone (the Undo toast), as before. Using kibble, a fish dinner or a treat can
be undone. **A feast and the boosts can't**: what is earned while they last is worked out with them, and an undo of
a boosted reward pays back the boosted amount, which needs the boost to stay. A boost only ever starts during a day
(it is never taken away), so an undo and its redo always pay the same. Amounts already paid (the focus session's
skip) are taken back as they are, without boosting them again. A mystery box can't be undone either: what it held
has been seen.

### D32. Rerolls, freezes, repairs and boxes

- **Quest rerolls** are on Progress: tap a quest (not a done one) to swap it, 20, 40 then 80 coins, 3 a day. The new
  quest is the next in the day's order that isn't shown and **isn't already done** (a done one would pay at once).
  The heading says what a swap costs.
- **Streak freezes** are in the Shop's new Extras tab: 150, 300, 600 coins a month, at most 2 held, from level 5
  (the plan gives no level; I picked the same as treats).
- **Streak repair** shows in Extras only on the day after a streak of 3 days or more was lost (`kRepairMinStreak`;
  repairing a 1-day streak for 5 stars made no sense), for 5 stars + 1 per 10 days, once a month. A repaired streak
  carries on under the day's new one (lost + today).
- **Mystery boxes:** 150 coins or 10 stars (two rows, "Mystery box" and "Star box"), from level 10. They follow
  the gift rule (D26): only things you could buy now, or legendary ones, with better odds (rare 40 %, legendary
  10 %). Not sold once the pool is empty.

### D33. Away mode

In Settings: pick 1 to 14 days ("Away for"), then "Go away"; "I'm back" ends it early and gives back the days not
used (today counts as used). While away: no food needed, no quests, and the streaks wait (a day away neither adds
to nor breaks them). The boss's healing (phase 5) will pause too. 14 days a calendar year.

### D34. The simulator's players and food

The simulator's players now keep a week of kibble in the pantry and serve a fish dinner at the weekend, instead of
buying everything (they would have bought boosts every day). Food costs every player about 55-60 coins a week.

## Economy overhaul, phase 5: challenge

The simulator, 180 days, after phase 5 (plan targets in brackets):

| | Max | Steady | Light | Casual |
| :--- | :--- | :--- | :--- | :--- |
| Coins a day | 192 (180-220) | 167 (130-170) | 123 (100-130) | 44 (50-80) |
| Stars a week | 18.9 (16) | 18.8 (14) | 17.0 (10) | 6.1 (4) |
| Level at 6 months | 44 (~42) | 39 (~38) | 33 (~32) | 23 (~22) |
| Boss beaten on | Sat (Thu-Sat) | Sat (Thu-Sat) | Sat (Thu-Sat) | Thu (Fri-Sun) |

### D35. The adaptive boss: smaller than the plan's, with fewer tiers

- **HP = 60 % of the median weekly damage** of the last 3 weeks, not the plan's 80 %. With 80 % and the tiers, the
  tier climbs every week until the boss can only just be beaten, so every player beat it on Sunday (or not at all).
  At 60 %, a tier-1 boss falls on Friday and a tier-3 one on Saturday.
- **At most tier 3** (`kBossMaxTier`; the plan gives no top), and **+10 % HP per tier, added, not multiplied**. With
  tier 5, everyone sat at tier 5 and got 4 stars a week more. Tier 3: up to +2 stars.
- **It heals on a day with fewer than 2 goals** (`kBossHealGoals`), not the plan's 3. The simulator's Casual player
  meets 2 goals a day: with the plan's rule the boss healed 10 % every day, and it was beaten once in 25 weeks. Now
  only a day with almost nothing done heals it. Other choice: the plan's 3, and a Casual player rarely beats it.
- **Legendary loot from tier 3** (`kBossLegendaryTier`), while there is a legendary thing to find.
- A week with no boss (the device off) counts as no damage, so coming back after a break meets a small boss.
- **Picked: all of the above.** Other choices: the plan's numbers (Sunday bosses), or a top tier of 5 (more stars).

### D36. Easy, medium and hard quests

- The 8 old quests split into 4 easy (2 glasses before noon, an activity, pet 3 times, weigh in) and 4 medium (water
  goal, vitamins before 10:00, move 45 minutes, finish 2 tasks). 5 new hard ones: every dose within 15 minutes, the
  water goal by 17:00, two activities, clear a list of 4 or more tasks, move 60 minutes.
- **The hard quest pays a star and 35 XP, but the same 10 coins.** The plan only says "pays a star"; with 15 coins
  Steady earned 171 coins a day, over its 170. A swap keeps a quest's level (a hard one is swapped for a hard one).
- The morning card shows the hard one in gold ("the gold one pays a star"); Progress adds "(+1 star)".

### D37. The weekly challenge

- 8 challenges: move 150 minutes, 21 glasses before noon (the plan's example had 28, which is 4 every morning;
  I picked 3), 5 days with every dose on time, 6 focus rounds, 3 Perfect Days, 15 tasks, the water goal on 6 days,
  5 activities. +60 XP, +60 coins, +2 stars. A week without vitamins never gets the doses one.
- It is on the morning card on Mondays and on Progress every day (with how far it has got). **A tap on it on
  Progress swaps it**, once a week, 50 coins (`kChallengeRerollPrice`), from level 5 like quest swaps, with Undo. A
  swap never brings one that is already met.
- An undo that makes it no longer hold takes the reward back while the week lasts (the exact-undo rule).
- It keeps counting on days away (away mode pauses quests and streaks, not the week).

### D38. The Casual player earns less than the plan's 50-80 coins a day

The simulator's Casual plays 5 days a week, meets 2 of the 4 goals (6 of 8 glasses, 20 of 30 minutes), and so never
has a streak or a Perfect Day: no streak chest and few stars. It earns 44 coins a day (37 before phase 5). The
plan's 50-80 assumed a casual player who keeps a weekday streak. Choices:
- **Accept it, and check Casual against 40-80 in the simulator** (picked): earning less for meeting fewer goals is
  the point of the overhaul.
- Raise the habit rewards (glass and task coins): everyone earns more, and Max and Steady go over their targets.
- Phase 7's welcome-back (rested) bonus helps players who skip days, but it pays XP, not coins.

### D39. Stars are above the plan's targets

Max and Steady earn about 19 stars a week, Light 17 (plan: 16, 14, 10). The simulator's players make every day a
Perfect Day (7 stars a week) and often do the hard quest; the plan's Steady doesn't. Stars are only spent on boxes,
streak repairs and a few catalogue things until phase 6 brings rooms and wearables. Choices: **leave it until
phase 6's star sinks and check again then** (picked); or pay the Perfect Day star only from 4 Perfect Days in a week;
or make the hard quest pay a star only every other day.

### D40. The streak chest opens when the day ends

The plan puts the chest in the evening wrap-up. It opens when the day ends instead (with the streak), and the
wrap-up says what it will hold ("...and the streak chest holds 10 coins"). Opened in the wrap-up, an undo later
that evening would have to take it back, and it would be lost on a night the wrap-up was not looked at. Its coins:
5, 5, 5, 10, 10, 10, 40 for the 1st to 7th day of each week of the streak (the plan's "day 1 gives 5, day 7 gives
40"; I trimmed the middle days to keep Steady under 170), and the 7th day also holds a treat (catnip, sardine, then
yarn, while the pantry has room).

### D41. On-time bonuses and clear the list

- **On time** pays +50 % of the source's XP (no coins): a dose within 30 minutes of its time, either side; a task
  with a time, done by that time (only one that paid, so the task cap still holds); a weigh-in within an hour of its
  reminder, either side.
- **Clear the list**: every task of the day done, with at least 2, +20 XP and +10 coins once a day.
- The plan's **hydration combo** (3.3) is not in phase 5's list, and is not done.

## Economy overhaul, phase 6: the long game

### D42. Trophies: the 80 of Idea.md, a few changed

- **All 80 are in**, on 8 shelves, with Idea.md's names and tiers (28 bronze, 30 silver, 20 gold, 2 platinum).
  They pay **stars and XP, no coins** (bronze 1 star, silver 2, gold 5, platinum
  15, as the plan's 6.7; Idea.md had coins too, which would push Steady past its coin target).
- **Changed, because the game doesn't keep what the original needs** (it would need new saved history):
  - Full Session: "4 focus rounds in a day without a skip" (not "a whole session").
  - Unbroken: "5 days in a row with focus rounds and no skip" (not "5 sessions in a row").
  - Mix It Up: "try all four activity types" (ever, not in one week).
  - Punctual and Punctual Pro: 30 and 100 doses, tasks *or* weigh-ins on time (the on-time bonus of D41), not
    doses within 15 minutes and tasks by their time separately.
  - Holding Steady: 4 weeks since the goal was reached with no weigh-in more than 1 kg over it.
- **Lifetime counts** come from the days kept (60) plus a saved total of the days forgotten (a `lifetime` line),
  so an undo takes a trophy back exactly (and its reward), and nothing needs counting twice.
- **A save from before trophies** wins at once every trophy its history already earns (only from its last 60
  days, and its streaks). Every save is a phase-2 fresh start, so in practice this only happens to test saves.
- **Not done yet (art):** the cabinet in the cat's room on Home, and the trophy's own celebration (it uses the
  milestone one, "Trophy!"). The Trophies screen is text: one shelf per screen, a tap on one says how to win it.
- Stars now: Max 25.7 a week, Steady 24.8, Light 21.8, Casual 8.7. The plan's 450 stars in 6 months for Steady
  (with trophies) is about 17 a week. See D39: the star sinks of phase 6 (rooms, wearables, fur) come next.
- *Measured again with part 2 (the simulator is deterministic):* Max 28.5 stars a week, Steady 27.9, Light 23.6,
  Casual 8.2. The figures above came from a run before part 1's last changes. In 90 days the simulator's Steady now
  spends 155 of its about 360 stars on the catalogue (it buys whatever it can afford); the rooms of part 3 are the
  big sink still to come.

### D43. Wearables: three slots, bought with coins first, then stars

- **12 wearables, one on each of the cat's head, neck and face** (`WearSlot`), saved as `wear SLOT KEY`. The plan
  said "hats, collars, glasses"; three slots let a hat, a collar and glasses be worn together without the cat looking
  like a pile. Other choices: one slot (one thing at a time, simpler, but little to collect) or free placement (too
  fiddly on a round touch screen).
- **Prices** (`kCatalogRules`): collar 200 coins (level 6), bow 250 (8), bandana 300 (9), party hat 450 (12), round
  glasses 500 (14), bell collar 600 (16), all from a young cat and bond 1 to 4; then the beret 400 + 10 stars (level
  20, bond 5), sunglasses 300 + 15 stars (24, bond 6), the cape 40 stars (30, bond 8), and the wise old scarf
  20 stars (level 30, an elder cat). The crown is legendary (a gift or boss loot), the founder's scarf a founder's
  (it goes on at the start, and only a founder's shop shows it).
- **Bought or given, a wearable goes straight on if its slot is empty**, like a room item; tapping its row in the
  shop puts it on (swapping out what was there) or takes it off. An undo of the purchase takes it off again.
- **Drawing:** each is a small picture on top of the cat (`dress_cat()` in `src/ui/widgets.cpp`) on Home, Activity,
  the morning card and the alarm: a hat's bottom on the top of the head, glasses' middle on the eyes, a collar's top
  under the chin, as shares of the cat picture's height, the same for every life stage and mood. A new cat drawing
  with its head elsewhere needs those three numbers changed. Each costs one small image, made the first time
  something is worn in its slot.
- **Not done:** wearables per mood (a hat tilting when the cat is sad), and the plan's life-stage looks (an Elder's
  portrait): later, with art.

### D44. Fur colours are painted into the cat's picture, not drawn over it

- **5 fur colours** (ginger 20 stars at level 15, grey 25 at 18, cream 30 at 22, night 40 at 26, golden 80 at 30
  with 30 trophies), all for an adult cat, stars only, one at a time (`fur KEY`). Never in gifts or boxes: they are
  the star sink you choose. The golden coat is rare, not legendary, because legendary entries are never sold.
- **How it is drawn (speed):** the big cat pictures are already copied into 16-bit colour in memory when shown (the
  fast copies of the groundwork). The coat is painted into that copy as it is made: every pink of the cat's coat
  becomes the coat's colour, as much darker as it was darker than the main pink, so the shading stays; the outline,
  eyes and white highlights are left alone. A coat change remakes the copies on screen once. So a coloured cat costs
  **no extra memory and no extra time per frame**. Other choices: LVGL's image recolour (simple, but it tints the
  whole picture, eyes too, and costs time on every frame the cat breathes); or a set of cat pictures per coat (the
  best look, but 5 times the cat art on the card).
- The moods that already recolour the cat (sick, unwell, and so on) have no pinks, so they keep their colour under
  any coat: the mood still shows.
- The colours (`kCoats` in `widgets.cpp`) are the UI's; the shop's swatches are made from the same numbers by
  `tools/make_placeholders.py`.

### D45. Bond perks: a greeting at bond 3, a Sunday present at bond 5

- **Bond 3:** when you pick the device up (a wake that is not a reminder's) and Home shows, the cat hops and sends
  a heart. **Bond 5:** every Sunday night the cat brings a present, opened like any gift (not on a day away, and
  only while there is something left to find). Both numbers are in `balance.hpp`.
- **Bond 7 and 10:** done later, as the plan says them (D62).
- **Life-stage perks** are the stage gates on the catalogue (wearables from a young cat, fur colours from an adult,
  the wise old scarf for an elder).

### D46. Rooms are scenes: a whole other background, the room items come along

- **4 scenes**, stars only, one at a time (`scene KEY`): Garden 40 stars (level 15), Cosy bedroom 70 (level 25, an
  adult cat), Attic hideout 100 (level 30, adult), Castle hall 150 (level 40, an elder cat: about six months in).
  The plan's numbers (40 to 150 stars; Garden L15, Bedroom L25 Adult, Attic L30, Castle L40 Elder).
- **A scene replaces Home's whole background** (`view_<key>`, on the card like the wallpapers). The room items stay
  in their four spots, and the wallpaper is kept (it shows again when you move back to the first room). Other
  choices: each scene with its own spots and items (much more to save, and a room's items would have to be bought
  again per scene); or scenes as wallpapers (then a garden would still have the room's floor and window).
- In the shop they are on the Walls tab ("whole room", "Move", "Here"), and never in gifts or boxes (a star buy you
  choose, like the fur colours). The simulator's Steady now spends 265 of its about 360 stars in 90 days.
- **Placeholders** are the room of `art/view_home.png` with a different wall and a tint (green, lavender, wood,
  stone), so they are easy to tell apart and obviously not the final art (A3).

### D47. Upgrades need their base owned and take its place

- **5 upgrades** (`kUpgrades` in `catalog.cpp`): Leafy plant (of the potted plant), Flowering plant (of the leafy
  plant), Cuckoo clock (of the wall clock), Scratch tower (of the scratching post), Castle bowl (of the fish bowl).
  Each costs about twice its base and unlocks a few levels later. The plan also named the cat tower: the catalogue
  already has a cat tree, so the scratching post's upgrade is the scratch tower instead.
- **The base must be owned** (not only bought once: an undo takes that back too). The shop says "Upgrade", and a tap
  "Needs the Potted plant first". It is a `Gate` (`Gate::Base`), so gifts and boss loot never jump it either.
- **Buying one keeps the base** (no trade-in), and if the base was up, the upgrade takes its spot; an undo puts the
  base back. Other choice: the upgrade replaces the base (sold back or lost). Keeping it lets you swap between the
  two, and nothing is lost by an undo.
- **Not done:** a "level 2" of wearables. Later, with art. The Elder portrait is done (D63).

### D48. Expedition routes: one more per activity type, unlocked by treasures

- **4 routes**, one per activity type: Beach walk (walks), Titan's tower (weights), Street party (dance), Sky voyage
  (other). Each is a catalogue entry (`Kind::Route`) on the Shop's **Extras** tab: 300 coins + 5 stars (the plan's
  price), from level 12, 14, 16, 18 and **10, 15, 20, 25 treasures found** (a new gate, `Requirement::treasures`,
  counting `Focus::completed`).
- **Bought, it is chosen at once**; a tap on its row ("Chosen" / "Choose") switches that type's trips between it and
  the first expedition. A trip remembers which it took (`focus_type TYPE ROUTE` in the save).
- **Its own checkpoints, treasure and six souvenirs**, in the souvenir bits after the first expedition's (bits 6 to
  11 of the same number, so nothing new is saved for them). The Activity page counts both ("souvenirs 3 / 12").
- **The same rewards** as the first expedition: a route is something new to see and collect, not more coins.
  Other choice: a bigger treasure on a route (more coins: Max and Steady would go over their targets).
- Only one route per type for now (`kExpeditionsPerType` = 2). More can be added to `kRoutes` in `focus.cpp`, but
  the save's souvenir bits allow five expeditions a type (30 bits).

### D49. Personality traits: four, from the last 30 days, nothing saved

- **Athletic** (the activity goal met), **tidy** (3 tasks done), **studious** (2 focus rounds), **splashy** (the
  water goal met). The cat has a trait while its habit was kept on **18 of the last 30 days** (today included). It
  can have several; Progress shows the strongest before its age ("Athletic adult - bond level 4 - ...").
- **Worked out from the days kept**, not saved: an undo changes it too, and old saves get their traits at once.
  Other choice: a trait fixed once earned (it would need saving, and it would stop following your habits).
- **Trait items:** a wearable for each (sweatband, bow tie, reading glasses, swim goggles), 300 coins + 10 stars from
  level 10, sold only to a cat that has the trait now (a new gate, `Requirement::trait`; one bought is kept when the
  trait goes). The plan's "trait items via a new gate".
- **Not done:** traits changing how the cat acts (an athletic cat stretching on Home): that needs art.
- Stars now (90 days in the simulator): Steady earns about 360 and spends about 350; Max spends 320, Light 210.
  The star sinks of phase 6 have caught up with D39.

## Economy overhaul, phase 7: seasons and welcome back

### D50. The rested bonus pays XP on the day you come back

- **Rested days:** each day before today without a check-in (petting, a glass, a dose, a task, an activity, a
  weigh-in), counting back from yesterday, up to 5. Days before the cat was adopted don't count, and nothing is
  saved for it: it is worked out from the days kept.
- **The bonus:** each rested day is worth 20 bonus XP, **on the day you come back only**: habits pay +50 % XP until
  it is used up (5 rested days: up to 100 XP, about a level's worth early on). The plan says "until one day's worth
  is used up"; I read that as a pool used on the comeback day. Other choice: keep the pool across days until used
  (needs saving, and a player who comes back for a minute would carry it on). XP only, no coins: the coin targets
  hold (the simulator's Casual, who skips two days a week, goes from level 16 to 17 in 90 days; nobody's coins
  change).
- **Exact undo:** the bonus is worked out from the day's total of habit XP (`DayLog::rested_xp_base`, saved at the end
  of the day line), like the soft cap.
- **The welcome-back quest:** with 2 or more rested days, the day's easy quest is "Welcome back! Pet the cat". It
  pays like any easy quest. The morning card's line says "Welcome back! Rested: +60 bonus XP today".

### D51. Seasons follow the calendar: six a year, a track of 30 tiers each

- **Six seasons of two calendar months:** Snowfall (January and February), Blossom, Sunshine, Seaside, Harvest,
  Starlight (November and December). Each starts on the 1st of its month, so a season is 59 to 62 days long. Other
  choice: seasons of a fixed number of days from adoption (every cat out of step with the calendar and the
  real-world seasons the names suggest).
- **The track:** every XP earned in the season fills it, 700 XP a tier, 30 tiers (21,000 XP). The simulator's Steady
  player earns about 420 XP a day and fills it in about 50 days; Casual (about 150) reaches about tier 13. Other choices: fewer tiers, or a track that counts habits instead of XP (it
  would need its own numbers and saving for every habit).
- **What a tier pays:** most tiers a hit on the boss (40 damage). Every 3rd a star, tiers 5, 15 and 25 two stars,
  and tiers 10, 20 and 30 the season's three items (a thing for the room, another, then something to wear), or 3
  stars if the item is owned already. That is 13 stars a season, about 1.5 a week. **No coins:** Steady stays at 168
  coins a day (the target is 130 to 170). Stars a week in the simulator: Max 28.5 to 31.0, Steady 27.9 to 30.0, Light
  23.6 to 25.2, Casual 8.2 to 8.7.
- **Exact undo:** the track is the season's XP total, so an undo that takes XP back below a tier takes the tier's
  reward back too (the item as well: `SeasonTrack::items` remembers which tiers gave an item rather than stars).
- **A new season starts a new track**, at 0. What the old one gave is kept. The first season starts quietly when the
  game does; later ones say "Snowfall season! A new season track to fill".
- Saved as one new line, `season ID XP ITEMS`; a save without it starts the current season's track at 0.
- **Progress has a third button, Season**, which opens the track: the tier, a bar, the next three tiers, the three
  items (ticked once reached), the season's rug and its boss.

### D52. Season items are never sold; each season's rug is sold only in its season

- **The track's 18 items** (3 a season) are never sold: the Shop shows them as "Season" ("From the Snowfall season
  track"). **From two seasons later** they can come in gifts and mystery boxes (`balance::kSeasonBoxAfter`), so one
  missed isn't lost for ever but is not on offer in the next season either. Other choice: never again (harsh for a
  six-month game), or in the boxes at once (no reason to play the track).
- **Seasonal stock:** a rug for each season, 600 coins from level 8, sold only in its season (a new gate,
  `Gate::Season`: "Sold in Snowfall (January and February)"). One bought is kept. The plan's "seasonal stock" was
  open on how much; one rug each keeps the art small.

### D53. The season's last week has the season's own boss

- In the week whose next Monday is in another season, the weekly boss is the season's: Blizzard Blob, Pollen Puff,
  Sunburn Slug, Sandcastle Crab, Pumpkin Grump, Tinsel Troll. It has the same HP rules and rewards as any boss (only
  the name and the look change), so the economy doesn't move. Other choice: a tougher finale boss with more loot.
- They show the blob until they are drawn (A3), like the eight weekly bosses.

## Economy overhaul: the rest

You chose the rest of the economy next (2026-12-23): the hydration combo, the featured stock, bond 7 and 10, the
Elder portrait, then phase 8. In the simulator only; the board stays on economy phase 1 (D23).

### D60. The hydration combo pays XP and boss damage, not coins

- **The rule (plan 3.3):** a water reminder answered with a glass within 15 minutes (`kWaterIgnoredMin`, the same
  15 minutes after which the cat is thirsty) adds to a run; one left longer ends it. A run of 4
  (`kWaterComboLength`) pays once a day. An hour with no reminder (the goal met, quiet hours) neither adds nor ends.
- **No new saved data:** it is worked out from the day's glasses and the hours reminded, which the save already
  holds. An undo that breaks the run takes the reward back exactly, and the reward is a new source, `water_combo`,
  a new name in the save's "earned" lines that older saves don't have.
- **The reward. Choices:** (a) 10 coins, as the plan says; (b) 10 coins and raise Steady's and Light's coin targets;
  (c) 5 coins and raise Steady's; (d) XP and boss damage, no coins.
- **Picked by you: (d)**, 10 XP and 10 boss damage. In the economy simulator, which now answers each hour's
  reminder a few minutes after it, 10 coins took Steady from 168 to 178 coins a day (target 130 to 170) and Light
  from 123 to 133 (100 to 130); even 3 coins put Steady over. All four players stay in their targets.
- **On screen:** a pop-up, "4 water reminders in a row: +10 XP" (checked in the simulator).

### D61. The featured stock: 3 entries a week from the 9 nearest, bought without their gate

- **The rule (plan 5.3):** each week 3 entries still locked (`kFeaturedItems`) can be bought at their price without
  their gate. They come first in their Shop tab, "Featured this week" in gold.
- **Which entries. Choices:** (a) any of the locked entries; (b) the 9 nearest by level (`kFeaturedFrom`).
- **Picked: (b).** With (a), a level-5 player would often see the Castle or a level-40 item, out of reach and
  skipping half the game. The nearest 9 are a step ahead, which is the plan's "something is always within reach".
- **Left out:** upgrades (their gate is owning the one before), season rugs (sold only in their season), and the
  pantry. **Gifts and boss loot still need the gate:** only buying skips it.
- **Saved. Choices:** (a) worked out from the week number, like the quests (nothing saved); (b) picked once and saved.
- **Picked: (b)**, a new line `featured WEEK key key key`; an older save gets its picks at the first tick. What is
  still locked changes during the week (a level-up), so (a) would change the picks under you.
- **Checked:** a unit test (the picks, buying one, Undo, the same picks after a level-up and after a load, a new
  pick the next week), the economy simulator (all four players still in their targets) and the Shop in the
  simulator (a fresh game's week: the Moon poster, the Red collar and the Pink bow).

### D62. Bond 7 follows your finger, bond 10 dances

- **The rule (plan 6.3):** from bond level 7 (`kBondFollowLevel`) a finger held still on Home's floor (not on the
  cat or a button) draws the cat that way, up to 60 px from its place; let go and it walks back after 1.2 s. From
  bond level 10 (`kBondDanceLevel`), left alone on Home for 8 s after the screen wakes, it does a little dance (a
  sway, two hops and a heart), once a wake.
- **What they could be. Choices:** (a) as the plan says, things the cat does; (b) rewards: an extra treat a week at
  7, +5 % gift chance or a "Best friends" title at 10 (the ideas in D45).
- **Picked: (a).** The plan's words, no new art (they move the cat's picture), no new saved data, and nothing that
  moves the economy. Not during a focus session, an overlay, or with the screen dimmed.
- **A finger that moves is a swipe:** past LVGL's 10 px the tileview takes it and changes page, so the cat follows
  where you hold, not a drag.
- **Checked in the simulator** with a save at bond 11: held left and right of the cat it walks 60 px each way and
  back; untouched it dances 8 s after the last touch.

### D63. The Elder portrait is sold to an elder cat, for coins and stars

- **The rule (plan 6.4):** a room item for the left wall, `elder_portrait`: the cat's face in a gold frame. For a
  wise elder (day 180, `LifeStage::Elder`) from level 30, 800 coins and 20 stars, like the Beret.
- **How you get it. Choices:** (a) sold, gated by the elder stage like the Wise scarf and the Castle hall; (b) given
  free the day the cat becomes an elder, a present to open.
- **Picked: (a).** It works like the other two elder entries, needs no new saved data or event, and a gift can't
  hold one chosen entry (what a gift holds is picked when it is opened). (b) would feel more like a capstone; say if
  you want it, and it becomes a present on the day the cat turns elder.
- **It doesn't wear the cat's coat:** the portrait is drawn pink like the cat's art. Painting a fur colour into it
  would need the copy that the big cat pictures get (more memory); later, with its real art, if wanted.
- **Checked:** a unit test (locked a day before the elder stage, bought on the day, put on the left wall, undone),
  the economy simulator (all four players still in their targets) and Home in the simulator with it on the wall.

### D64. Phase 8 waits: the reward jar and social gifts

- **Picked by you (2026-12-23): skip phase 8 for now.** The economy work stops at D63.
- **The reward jar (plan 5.4), when it comes back. Choices:** (a) set the reward's name and price on the device, with
  the text entry the New task screen already has, and let the web page edit it later; (b) build the web config page
  first (a small web server on the board, over Wi-Fi), then the jar on it. My recommendation is (a): it is small and
  works in the simulator straight away.
- **Social gifts. Picked by you: later.** Choices for then: (a) two devices on the same Wi-Fi find each other and
  swap gifts (two simulators can stand in for two devices); (b) through a small internet service, so friends
  anywhere can send them, which needs hosting and accounts or pairing codes. Nothing is built: there is one device
  to test with.

## Leftovers from the plans (2026-12-24)

You asked me to do what the plans still had, without your input. These were missed, not saved for later.

### D65. What one tap earned is a second line on that action's pop-up

- **The rule (plan 9.7, speed plan 7.5):** a tap's rewards, from every source at once (the glass, a quest, a
  Perfect Day, a level's star), are added up and shown as one line, "+25 XP +1 coin +1 star".
- **Where. Choices:** (a) a second line on the action's own pop-up ("Glass 1 of 8", with its Undo); (b) a pop-up of
  its own after it; (c) a floating "+..." over the cat.
- **Picked: (a).** One pop-up for one tap, which is what the plan asks, and no new widget to draw. (b) is a second
  pop-up for the same tap, and (c) would draw over the cat, which the pop-ups never do. On one line it ran off the
  round screen, so the rewards go on a line of their own.
- **What gets it:** pop-ups a tap shows (water, vitamins, tasks, weigh-in, the Shop's) and an activity saved
  ("Walk: 30 min saved"). Rewards that come by themselves (a finished expedition, the streak chest at midnight) keep
  their celebration or pop-up, which already says what they paid. The celebrations (quest, level up, Perfect Day)
  still play after it, one at a time.
- **Checked in the simulator:** the first glass of a new game, "Glass 1 of 8" over "+25 XP +1 coin +1 star" (the
  glass and a first trophy), and the second, "+5 XP +1 coin".

### D66. 35 days kept, the rest in a day archive on the card, and the days in PSRAM

- **The rule (speed plan 4.3, D14):** the save and RAM keep 35 days (`kKeepDays`, was 60). The longest look-back of
  any rule is 30 days (the personality traits, the Never Late trophy); everything older is in the lifetime totals.
- **The day archive:** each day forgotten is added to `PET/DAYS.TXT` in the save's own `day` and `earned` lines,
  written on the storage task just before the save that forgets it. A power cut in between can add a day twice
  (the later copy is the one); none is lost. Without a card the days aren't archived. About 110 KB a year. Nothing
  reads it yet: it is for charts or a CSV export, later.
- **Why now:** a 60-day save could grow past 24 KB, and then the device's flash mirror stops being written (the
  copy that keeps the game when the card fails). Every save also writes all the kept days.
- **The days in PSRAM. Choices:** (a) fixed-size day logs, as D14 planned; (b) the days' memory from PSRAM
  (`pet::day_memory`, set by the board at start-up). **Picked: (b).** Each day is about 300 bytes in small blocks,
  and on the board any block under 1 KB goes to internal RAM, the scarcest (its low point is 36 KB, the budget
  32 KB). 35 days in PSRAM frees about 11 KB of internal RAM (60 days in internal RAM held about 20 KB). Fixed-size
  logs would cap the glasses a day, and still need (b) to leave internal RAM.
- **Saved data:** unchanged. A save with 60 days loads, and forgets its oldest 25 into the archive at the first
  save. Older firmware reads a 35-day save.
- **Checked:** unit tests (a forgotten day's lines in the archive, as the save wrote them; the store adds them to
  `DAYS.TXT`; the days use the platform's memory, and blocks from before it was set are freed all the same), the
  economy simulator (all four in their targets), the simulator 40 days on (`DAYS.TXT` holds the first day, the save
  36), and `tools/esp32.sh build`. **Not yet on the board:** the board runs economy phase 1 (D23).

### D67. The room isn't drawn as one picture

- **The plan (speed plan 7.1, economy plan 9.7):** draw the room's background, wallpaper and items once into one
  466 × 466 picture in PSRAM, so Home draws one picture instead of a stack of sprites.
- **Measured first, on the board** with the new `room on|off` console command (it hides the room's sprites, which
  is as fast as one picture could get). Phase 1 (32191ad): Home's breathing frame 20.7 ms with the room, 19.0 ms
  without. Phase 7 with a furnished room (look-only build, D68): 18 ms with it, 16 ms without; the frames between
  breaths are 3 ms either way. Only the cat's area is redrawn, and the room under it is a few small sprites.
- **Choices:** (a) build it; (b) don't. **Picked: (b).** It would save at most about 2 ms on one frame in a few,
  and cost 434 KB of PSRAM, the scarcest memory on phase 7 (its lowest is 395 KB during a swipe, D68), plus code
  to make it again whenever the room changes. If Home's frames become a problem, this is the first thing to try.

### D68. Pages opened on the board, phase 7 measured, and a 200 ms stall fixed

- **New console commands, in both branches:** `open NAME` opens a page or overlay and times the opening call and
  its frames; `wake` wakes the screen as a reminder does (no ceremony); `room on|off` (D67).
- **The look-only build** (`tools/esp32.sh look SAVE`): the firmware of this branch, with a save built in, that
  never saves and never marks itself good. Installed over Wi-Fi like any update, it runs its own game and leaves
  the device's save untouched; the next restart rolls the board back to its own firmware and pack. This is how
  phase 7 was measured on the board without putting it there (D23). Checked twice: after each run the board was
  back on 32191ad, pack c34a088d, with its game unchanged.
- **Phase 1 (32191ad):** every page and overlay's first frame within 62 to 140 ms. The budget is 150 ms: met.
- **Phase 7, first run:** pages on their own were within budget, but anything next to Home took 200 to 280 ms in the
  opening call, with first frames up to 530 ms. **The cause:** the Shop page, below Home, is refreshed every second
  while Home shows, and its sort asked `item_featured` (the entry's whole gate) at every comparison, while
  `season_of_item` and `upgrade_base` searched the catalogue by name each call: 6.2 ms a refresh in the simulator,
  many times that on the board.
- **The fix:** the Shop works out each entry's sort key once, and the season and upgrade of each catalogue entry are
  tables built once. The Shop's refresh in the simulator: 6.2 ms to 0.04 ms; Progress 1.7 to 0.06 ms.
- **Phase 7, after the fix:** every first frame within 45 to 126 ms. Swipes 36 to 37 ms a frame (were 57 to 68 ms;
  the budget is 33 ms), with one frame of 90 to 100 ms when Home arrives. Internal RAM lowest 34 KB (budget 32 KB).
  PSRAM lowest **395 KB** during a swipe, against a budget of 3 MB (phase 1: 0.75 MB): phase 7 has 17 sprites in
  memory, 4 MB. Both are still open against the budgets (speed plan, section 2).

### D69. Free PSRAM: art that isn't needed soon is let go

You asked me to look into freeing PSRAM on phase 7 (D68: 395 KB left at a swipe's lowest, against a budget of 3 MB).

- **What held it:** the art, 4 MB of the 6.5 MB heap. Six page backgrounds of 424 KB each were held all the time
  (every page is built at start-up), the alarm's recording (1 MB) was loaded at start-up and kept, and up to 2 MB of
  art no image showed was kept for reuse. A swipe needs about 870 KB more for its two snapshots.
- **Choices:** (a) as D59 recommended, only lower the budget for art not shown; (b) also let go of what isn't needed
  soon: far pages' backgrounds and the alarm's recording; (c) bigger changes from the speed plan, section 10: the
  code from flash (+1.6 MB, maybe slower drawing) or backgrounds drawn from flash (a new partition table, by cable).
- **Picked: (b).** (a) alone frees up to about 1 MB. (b) frees 2.7 MB and changes nothing you see in normal use:
  - **Backgrounds near the page:** only the pages in the current column and the columns either side hold their
    backgrounds (three at most). Moving to a page starts loading the background of the page beyond it, about 140 ms
    from the card, well before a swipe can get there. A jump across the row (`go_to`) loads the backgrounds near
    both ends first. Swiping twice within about a tenth of a second could show a page's background a moment late.
  - **The alarm's recording** is in memory from 5 minutes before the alarm until it stops ringing or snoozing
    (`Game::alarm_near()`, with a unit test), and while Settings shows, for its volume preview. If the device starts
    while the alarm rings, it beeps for the half second the recording takes to load.
  - **Art no image shows:** kept up to 256 KB (was 2 MB, of which the alarm took 1 MB): less than one background,
    many small sprites.
- **A bug the smaller budget found:** an image let go of its old picture before holding the new one, and letting go
  could free the new one first. With 2 MB that almost never happened; the smoke test caught it at 256 KB. Now an
  image holds the new picture first, and a sprite found in the last second is never dropped.
- **Checked on the board** with the look-only build (phase 7), the board rolled back after each run:
  - PSRAM free **1.14 MB → 4.0 MB**; lowest during swipes **248 KB → 2.96 to 3.1 MB**. Art in memory 4.1 MB → 1.3 MB.
  - No reloading round and round: one background read per page change (19 loads in the whole session).
  - Drawing unchanged: with the angle held (`turn 0`, `turn 90`), both builds swipe at 37 ms (0°) and 54 to 59 ms
    (90°) a frame, and Home's frames are the same. Opening a page: the opening call within 2 to 7 ms of before.
  - Runs that looked slower at first were the screen turning: the board is standing at about 39°, so the picture is
    turned unless the angle is held. Measure with `turn 0` from now on.
- **Simulator:** every page shows its background, after swipes and after jumps (Alarm, Weight plan); the alarm's
  recording loads 5 minutes before the alarm and is freed after it, and after leaving Settings. The `assets` script
  command is new (what art is in memory).

### D70. Updates from GitHub: releases, built and signed on this computer

You asked for GitHub to host the latest version, and for devices to update from there.

- **Where the files live. Choices:** (a) a GitHub release; (b) files committed to the repository; (c) GitHub Pages.
- **Picked: (a).** `releases/latest/download/` always serves the newest release's files, so the device's existing
  update server setting is enough: no new code to find the newest version. (b) and (c) would add 12 MB to the
  repository with every version.
- **Who builds and signs. Choices:** (a) this computer; (b) GitHub Actions, with the signing key as a secret.
- **Picked: (a),** as in D56: the key stays off GitHub, so someone who got into the GitHub account still couldn't make
  an update your device takes. CI must have passed on the commit, so a release is always tested code.
- **Versions:** the release's name (`v1.0.0`) is built into the firmware, so Settings shows the same version as GitHub.
- **A fix the board needs first:** GitHub sends each download on to a signed address of about 1000 characters (939
  measured). ESP-IDF's HTTP client has 512 bytes for a request, so firmware before this can't download from GitHub.
  It has 4 KB now, in PSRAM, only while fetching. GitHub's certificates are in the bundle the firmware has.
- **On the board** (2026-12-24): it runs `b781f02`, with the fix, installed over Wi-Fi from this computer. It then
  fetched a small file of another project's GitHub release, through both redirects over HTTPS, in 4 s (and refused it,
  as it isn't a manifest). Then the first release, `v1.0.0` (github.com/Zifoduk/Regotchi): downloaded from GitHub in 54 s,
  installed in 31 s, and kept after its trial, with the game as it was. The board checks GitHub once a day now.

### D71. Releases signed by GitHub Actions, with a key of its own

You asked to move the signing to CI, so a release needs only a tag, from any computer. This replaces D70's "who
builds and signs", (a), as the everyday way; releasing from this computer still works.

- **The cost:** someone who gets into your GitHub account could now make an update your device accepts. The device
  still asks before it installs one.
- **Which key. Choices:** (a) put the master key on GitHub; (b) a second key for GitHub, trusted beside it.
- **Picked: (b)** (`kReleaseKey`). If it leaks, a release signed here with the master key replaces it, over Wi-Fi.
  With (a) the only way back would be the cable. GitHub holds the only copy: a lost one is replaced the same way.
- **Who can use it. Choices:** (a) a repository secret, which any workflow on any branch could read; (b) a secret of
  an environment, `release`, only for `v*` tags and only after you approve the run.
- **Picked: (b).** The build runs in a job before it, without the key, since that is where other people's code runs.
  Actions and the build container are pinned to exact versions.
- **A last check:** release.py verifies the package against the keys in `update_keys.hpp` before publishing, so a
  wrong secret can't make a release devices would refuse.
- **The change-over:** devices on `v1.0.0` trust only the master key, so `v1.0.1`, which brings the new key, is
  released from this computer. A device must install `v1.0.1` (or a later release signed here) before one signed by
  GitHub.

### D72. Freeze recovery: a stuck board restarts by itself

You asked for this before the device is given to someone. Until now the watchdog only printed a warning when a core
was stuck, and holding PWR doesn't turn the board off, so a freeze lasted until the battery ran flat.

- **What is watched. Choices:** (a) only turn ESP-IDF's watchdog warning into a restart (it sees a core that is kept
  busy, but not two tasks waiting for each other); (b) also the main loop, and LVGL's task through a heartbeat.
- **Picked: (b).** Two tasks waiting for each other leaves the cores idle, so (a) would miss it. A stuck memory card is
  caught later: saves queue up behind it until the main loop has to wait too.
- **How long. Choices:** (a) 5 to 10 s; (b) 60 s.
- **Picked: (b).** Writing an update keeps the storage task busy for 30 to 60 s, and the main loop can end up waiting
  for it. A restart then would cut the update short.
- **What is lost:** changes since the last save, normally about 2 seconds' worth.
- **Not covered:** a fault that comes back at every start restarts the board again and again. During an update's
  10-second trial that rolls the firmware back; after it, nothing does. The safe mode in Idea.md would cover that.
- **On the board** (2026-12-24, over v1.0.1): `freeze` restarted it after 60 s and `freeze screen` after 69 s, with the
  save and the game unchanged. Both cores were idle in each, so (a) would have missed them. `update copy` then wrote a
  whole 7.5 MB slot in 57 s, with pages opened meanwhile, without a restart, and the copy passed its trial.

### D73. Voice tasks on the board: your own Whisper server, and a keyboard

You asked for voice tasks to work on a device you give to someone, through Speaches on your ZimaOS machine and a
Tailscale funnel, and for a keyboard as another way in.

- **Where the address and key live. Choices:** (a) in the firmware; (b) in the board's flash, set over USB.
- **Picked: (b).** The firmware is public on GitHub, so (a) would publish the key. Updates leave the settings alone.
  The key is not encrypted there: someone who has the board could read it out, so give each device a key you can change.
- **Which model. Choices:** (a) `small.en`; (b) `base.en`.
- **Picked: (b).** On your server a short phrase took 22 s with (a) and about 5.5 s with (b). (b) makes more mistakes:
  it heard a computer voice's "five" as "IVE", which (a) got right. `voice model NAME` changes it.
- **How long to record. Choices:** (a) as long as the button is held; (b) at most 10 s.
- **Picked: (b).** A task is one sentence, and 10 s takes 312 KB of PSRAM until it is sent.
- **When it fails** the message says why (no Wi-Fi, no server, a wrong key), and **Type** is always on the same screen.
- **Privacy:** the recording goes to your server. The board logs its length and loudness, never the words, except for
  `voice test`. Tell the person you give it to.

### D74. What's new: a screen after each update

You asked for a screen after an update with the changes between the old version and the new one, from the release
change log.

- **Where the changes come from. Choices:** (a) GitHub's release pages, fetched after the update; (b) a fourth file in
  the update; (c) `CHANGELOG.md`, built into the firmware.
- **Picked: (c).** Firmware already out there fetches only its three files, so (b) would miss the next update. (a) needs
  Wi-Fi, and nothing signs the text. GitHub's release notes now come from the same file, so `--notes` is gone.
- **A release needs its section** in `CHANGELOG.md`: the build stops without it.
- **Which version it had. Choices:** (a) the game's save; (b) a file on the card.
- **Picked: (b)** (`PET/SEEN.TXT`). It is about the device, not the cat, so the save format stays as it is. The first
  time, the update log says which version was replaced, so it already works when updating from `v1.0.1`.
- **When. Choices:** (a) once; (b) on every wake until dismissed. **Picked: (b),** since nobody may be watching as the
  device restarts. It goes before the daily cards, which wait for the next wake.
- **An update rolled back** shows nothing, and the next one that works tells of both.

### D75. A tutorial, a guide and hints

You asked for a tutorial and hints for what can be done, maybe as a guide page with a simple section for each thing.

- **Where the guide is. Choices:** (a) a page of its own in the swipe row; (b) a screen opened from the top of Settings.
- **Picked: (b).** It is read now and then, and every page in the row makes the others further to swipe.
- **The tutorial. Choices:** (a) cards to read; (b) steps you do on the real pages. **Picked: (a).** It is quick to read
  or skip, and logs no glass you didn't drink. Each Guide topic's **Show me** goes to the real page.
- **Hints. Choices:** (a) one per page, once; (b) a tip every day. **Picked: (a),** as (b) soon repeats itself.
- **A game you already have** shows neither by itself. **Play the tutorial again** in the Guide brings both back.
- **Resetting the game** shows them again, since a new cat may mean a new owner.
