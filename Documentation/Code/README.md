# How the code works

Start here. This page shows how the pieces fit together. The other pages go deeper:

| Page | Read it when you want to... |
| :--- | :--- |
| [Game.md](Game.md) | change a rule: rewards, stats, streaks, the weight plan, reminders |
| [UI.md](UI.md) | change a screen, or **add a new page** |
| [Platform.md](Platform.md) | understand the simulator, the ESP32 board, the build and the tests |
| [Cpp_guide.md](Cpp_guide.md) | look up a piece of C++ you don't recognise |
| [Coding_standards.md](Coding_standards.md) | check the rules before writing or reviewing code (naming, layout, saving, the commit checklist) |

## The big picture

The code is split into layers. Each layer only talks to the one below it.

```
  platform/sim/main_sim.cpp          platform/esp32/main/main_esp32.cpp
  (a window on your PC)              (the real board)
            \                               /
             \  both implement hal::Platform (src/hal/hal.hpp)
              \                           /
               +------ src/app.cpp ------+      owns the one Game, runs the loop, saves
                          |
                    src/ui/  (LVGL)             draws the screens, turns taps into game actions
                          |
                    src/game/                   all the rules; no graphics, no hardware
```

- **`src/game/`** knows everything about the cat, your habits and the rewards, but nothing about
  screens or chips. You can test it on its own, so its rules have unit tests.
- **`src/ui/`** draws the screens with [LVGL](https://docs.lvgl.io/9.4/), the graphics library.
  It reads the game and calls the game's functions when you tap something. It never changes
  game data directly.
- **`src/hal/`** ("hardware abstraction layer") is a list of things the app needs from a device:
  the time, brightness, beeps, saving. The simulator and the board each provide them in their own way.
- **`platform/`** is the only code that differs between the PC and the board.

The same `src/` code runs on your PC and on the device. Get it right in the simulator and it
will behave the same on the board.

## Folder map

```
src/
  app.cpp / app.hpp       start-up, the main loop, brightness, saving
  save_store.hpp          where the save is kept: the memory card (PET/SAVE.TXT, daily snapshots, the day archive), NVS as a mirror
  game/
    game.hpp              the Game class: a table of contents of every rule (start reading here)
    state.hpp             all the saved data, grouped by feature
    events.hpp            the list of things that can "happen" (level up, reminder due, ...)
    balance.hpp           every tunable number (rewards, goals, timings), and kSources: every way to earn
    economy.hpp           the economy's types: Source, Payout, Wallet, Price, Requirement
    game.cpp              new game, the once-a-second tick, day logs
    save.cpp              saving and loading as text
    time_util.*           days, minutes, dates
    features/             one file per feature:
      water.cpp  vitamins.cpp  activity.cpp  weight.cpp  weight_plan.cpp  tasks.cpp
      task_parse.*  cat.cpp  focus.cpp  pomodoro.cpp  alarm.cpp  economy.cpp  boss.cpp  catalog.cpp  unlocks.cpp
      pantry.cpp  shop_extras.cpp  away.cpp  goals.cpp  challenge.cpp  trophies.cpp  traits.cpp  welcome_back.cpp  seasons.cpp
      reminders.cpp  guide.cpp
  ui/
    page.hpp              everything a page needs (include just this)
    page_list.cpp         where each page sits in the swipe row
    widgets.*             buttons, labels, rings, colours, tap handlers, text helpers
    ui.cpp / ui.hpp       the machinery: builds pages, moves between them, refreshes them
    notifications.cpp     the pop-up text and sound for each game event
    toast.cpp             the pop-up messages
    hints.cpp             a tip for each page, shown once
    celebration.cpp       the animation and tune for each big moment (level-up, Perfect Day, boss K.O....)
    sound.cpp             sound effects
    assets.cpp            finds each sprite and sound: built in, or from the asset pack on the memory card
    updates.cpp           updates: downloads one over Wi-Fi onto the memory card, offers it, applies it, tidies up
                          after the restart
    pages/                one file per page (+ page_template.cpp to copy)
    overlays/             one file per full-screen pop-up
  hal/                    hal.hpp (what a device must provide), audio_mixer.hpp, screen_turn.hpp (picture turning),
                          card_folder.hpp (the memory card), asset_pack.hpp, update_package.hpp, update_download.hpp,
                          update_keys.hpp, sha256.hpp, sha512.hpp and ed25519.hpp (updates: signed, from the card or
                          downloaded onto it), release_notes.hpp (which releases' changes are new to the device)
  audio/                  WAV files played instead of beeps
platform/sim/             the desktop simulator (SDL2)
platform/esp32/           the ESP32 firmware (ESP-IDF)
tests/test_core.cpp       unit tests for src/game
assets/sprites/           the pixel art (PNG)
tools/                    scripts: sprite and sound converters, hot reload, flashing, the asset pack and updates
                          (make_update.py makes one, serve_update.py serves it over Wi-Fi,
                          release.py publishes it on GitHub);
                          economy_sim/ plays four players through months of the game
```

## What happens when you tap the water button

This is the best way to see how it all connects. Follow it through the files:

1. **The device** reads the touch screen. The simulator turns the mouse into touches;
   the board's driver reads the real panel. Both hand them to LVGL.
2. **LVGL** works out that the touch landed on the water button and that it was a click.
3. **`ui/pages/home.cpp`** set that button up with `on_click(s_water_button, drink);`, so its
   `drink()` function runs. It calls the game: `game().drink(now());`
4. **`game/features/water.cpp`**: `Game::drink()` adds the glass to today's log, calls
   `earn(Source::Glass, d)` (XP, coins, boss damage, from `balance::kSources`) and records an event:
   `emit(EventType::Drank, ...)`. It may also complete a quest, which records another event.
5. Back in **home.cpp**, `drink()` shows a pop-up with an Undo button: `toast_undo("Glass 2 of 8", ...)`.
6. Because the handler was set up with `on_click`, **`ui::update()`** runs straight after it
   (`ui/ui.cpp`). It:
   - takes the game's new events. For each one, `notifications.cpp` plays the "drink" sound
     and the Home page's `on_event()` makes the cat hop happily;
   - refreshes the page on screen: Home's `refresh()` reads the new glass count from the
     game and updates the ring and the "2/8" text.
7. A moment later **`app.cpp`** notices `game.needs_save` is set and saves the game: it turns it into text and
   hands it to `save_store.hpp`, which writes it to the memory card and the device's flash on the storage task.

Every action in the app follows the same path: **tap → page handler → Game action →
events → update → refresh**.

## What happens every second

`app.cpp` runs a timer once a second. It calls:

1. `game.tick(now)` (`game/game.cpp`). If a new day has started, it closes the old day
   (streaks). Then each feature checks its timers and reminders: a vitamin is due, the alarm
   should ring, the focus trip is over... Each of these records an event.
2. `ui::update()`: the events become pop-ups and sounds, and the screen is refreshed (the
   clock, timers and stats change with time even if you do nothing).

## Where to go to change something

| I want to... | Go to |
| :--- | :--- |
| change how many XP or coins something gives | `src/game/balance.hpp` (and note it in `Documentation/Decisions.md`), then run `build/economy_sim` |
| change a pop-up message or its sound | `src/ui/notifications.cpp` |
| change what a page shows or how it looks | `src/ui/pages/<page>.cpp` |
| add a new page | copy `src/ui/pages/page_template.cpp`, see [UI.md](UI.md#adding-a-page) |
| change the order of pages | `src/ui/page_list.cpp` |
| add a setting | `src/ui/pages/settings.cpp` plus a `set_...` function in the game |
| change how a stat (hydration, energy...) is worked out | `src/game/features/cat.cpp` |
| change a quest or add one | `src/game/features/goals.cpp` |
| change a colour | `src/ui/widgets.hpp` (`colors::`) |
| change where a hat, collar or glasses sit on the cat, or a fur colour | `dress_cat()` and `kCoats` in `src/ui/widgets.cpp` |
| add or change a sprite | `assets/sprites/art/` (see the art guide) |
| say what a release changes (What's new, GitHub) | `CHANGELOG.md` |
| change a sound | `src/ui/sound.cpp`, or drop a WAV in `src/audio/` |
| add a new kind of data to save | `src/game/state.hpp` and `src/game/save.cpp`, see [Game.md](Game.md#adding-a-saved-field) |

## Golden rules

1. **The game never draws, the UI never decides.** Rules belong in `src/game/`; the UI only
   shows them and calls them. If you find yourself working out XP in a page, move it into the game.
2. **Change game data only through `Game`'s functions.** They give the rewards, record events and
   mark the game for saving. Writing `game().state.wallet.coins = 5` from a page skips all of that.
3. **Every tunable number lives in `balance.hpp`.** No magic numbers in the rules.
4. **Old saves must keep loading.** The device keeps its save across firmware updates. See
   `save.cpp` before changing what is saved.
5. **Check your change.** Run the tests and look at it in the simulator (see below).

## Checking your work

```bash
cmake --build build -j && ctest --test-dir build    # build everything and run the game tests
./build/tamagotchi_sim                              # try it in the simulator
python3 tools/sim_watch.py                          # or: rebuild and restart on every save
```

To see a screen without clicking through, run the simulator headless and take a screenshot:

```bash
./build/tamagotchi_sim --headless --fresh --save /tmp/test.txt --start "2026-12-14 10:30" \
  --script "wait 500; tap 233 437; drag 100 233 400 233 300; wait 800; shot tasks.bmp"
```
