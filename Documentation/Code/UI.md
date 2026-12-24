# The screens (`src/ui/`)

The UI is built with [LVGL 9.4](https://docs.lvgl.io/9.4/), a graphics library for small screens.
The screen is round and 466 × 466 pixels; anything outside the circle can't be seen on the device.

## Pages and overlays

A **page** is one screen in the row you swipe through. An **overlay** is a full-screen pop-up
that covers the pages until it's closed. While any overlay is open the pages are hidden, so LVGL doesn't draw them
under it (`hide_pages_under_overlays()` in `ui.cpp`): an overlay must therefore be opaque and cover the whole screen.

```
                     column 0    1          2       3       4       5       6
  row -1 (pull ↓):                        Cat
  row 0 (swipe ←→):  Weigh-in  Activity   HOME    Tasks   Focus   Alarm   Settings
  row 1 (swipe ↑):   Plan                 Shop

  Overlays: Progress (from Home's status line), Trophies and Season (from Progress; Back returns to it),
            New task (from Tasks and Session tasks), Wi-Fi and Battery
            (from Settings), Focus setup and Session tasks (from Focus), Alarm ringing and Focus check-in
            (by themselves), and the daily ceremonies: Morning card, Wrap-up and Report card (when the screen
            wakes, see below), Update (at start-up, when an update is on the memory card)
            and What's new (after an update), Guide (from Settings) and Tutorial (over Home for a new cat,
            or from the Guide)
```

The **Update** overlay (`overlays/update.cpp`) opens at start-up when `updates::init()` found an update on the
memory card, or as soon as a download (`updates::download()`, by itself once a day or from Settings > Updates >
Check now) has put one there, and it is a good time (`updates::good_time()`: no alarm ringing, no focus session or activity, and the
battery at `kUpdateMinBattery` or on USB power). It asks first; Update applies it on the storage task and shows each
step with a bar, and Later closes it until the next start-up. If a check fails it says what and nothing changes.

The **What's new** overlay (`overlays/whats_new.cpp`) lists what changed in every release since the version the device
had (`updates::new_releases()`), from [CHANGELOG.md](../../CHANGELOG.md). It opens at start-up after an update, and again
on each wake (before the daily ceremonies, not during a focus session) until **Got it** dismisses it.

The **Tutorial** overlay (`overlays/tutorial.cpp`) shows a new cat's owner the basics on a few cards. `present_tutorial()`
in `ui.cpp` opens it over Home, before the daily ceremonies, until it is finished or skipped; pop-ups wait while it is
up (`toast_hold()`). The **Guide** overlay (`overlays/guide.cpp`) explains everything in short topics: when you change
how something works, change its topic in `topics()` too. A **hint** ([hints.cpp](../../src/ui/hints.cpp)) is a tip shown
once, the first time you stay on a page: one line per page in `kHints`, and a `pet::Hint` in `state.hpp` (new ones at
the end, they are saved by number). What has been seen is in the save (`State::guide`).

The **Focus** page (`pages/pomodoro.cpp`) is a pomodoro timer that doubles as a sign: during a focus round the
whole page is red with BUSY, in a break green with BREAK, and the sign stays, big, on the dimmed screen. After a
minute untouched the device goes back to Home, except during a focus session, when it goes to Focus instead
(`go_resting()` in `ui.cpp`). The **Focus check-in** overlay opens by itself after each focus round (the Focus
page's `on_event` calls `pomodoro_check_in()`) but only shows outside a focus round, so it never hides the sign.
Mid-session it offers Next and Stop; after the last round, Continue (a tap for one more round, a hold for two)
and Done. The session is also the cat's expedition: a gold loot line tops the page, bonuses fly into it, and the
check-in ticks tasks off with `pomodoro_check_in_task()` so they earn the round's task bonus. When an expedition
ends (`TripDone`), Home shows its report card in the cat's place until tapped (`dismiss_trip_report()`). A finished
activity or focus session goes to Home by itself (`go_home()`; the automatic ones only if that page is `showing()`).

The layout lives in [page_list.cpp](../../src/ui/page_list.cpp). Each page is one file in
`src/ui/pages/`; each overlay is one file in `src/ui/overlays/`.

## Anatomy of a page file

Every page has the same four parts. Here is a cut-down version of
[tasks.cpp](../../src/ui/pages/tasks.cpp):

```cpp
#include "ui/page.hpp"            // 1. one include gives you everything

namespace ui {

static lv_obj_t* s_summary;       // 2. widgets that refresh() changes later

static void create(lv_obj_t* tile) {            // 3a. build the widgets, once
  page_title(tile, "Tasks");
  s_summary = label(tile, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_summary, LV_ALIGN_TOP_MID, 0, 76);

  lv_obj_t* add = button(tile, LV_SYMBOL_PLUS " New task", colors::tasks, 200, 48);
  lv_obj_align(add, LV_ALIGN_TOP_MID, 0, 326);
  on_click(add, [] { open_overlay(new_task_overlay); });   // what a tap does
}

static void refresh() {                         // 3b. copy game data into the widgets, often
  set_text(s_summary, "%d tasks", (int)game().tasks_today(now()).size());
}

const Page tasks_page = {                       // 4. tie it together
    .name = "Tasks",
    .create = create,
    .refresh = refresh,
};

}  // namespace ui
```

- **`create(tile)`** runs once, when the device starts. `tile` is the page's 466 × 466 area (a see-through box
  that fills the tileview's tile).
  Build everything here, including widgets that are only sometimes visible (hide them with `show(widget, false)`).
- **`refresh()`** runs every second and straight after every tap, while the page is on screen or
  next to it. It reads from the game and writes to the widgets. It must never change the game.
- **`on_event(event)`** (optional) runs for every game event, whether the page is on screen or not.
  Home uses it to make the cat react.
- `static` in front of a variable or function means "only this file can see it", so every page
  can have its own `create`, `refresh` and `s_summary` without clashing.

## Adding a page

1. **Copy** [pages/page_template.cpp](../../src/ui/pages/page_template.cpp) to
   `src/ui/pages/my_page.cpp`. It's a small working page: a number, a progress bar and a button.
2. At the bottom, **rename** `template_page` to `my_page` and change `.name`.
3. In [page.hpp](../../src/ui/page.hpp), **declare** it next to the others:
   ```cpp
   extern const Page my_page;               // pages/my_page.cpp
   ```
4. In [page_list.cpp](../../src/ui/page_list.cpp), **give it a place**. For example, to put it
   between Focus and Alarm, shift the columns after it along by one:
   ```cpp
       {&pomodoro_page,     4,      0},
       {&my_page,           5,      0},
       {&alarm_page,        6,      0},
       {&settings_page,     7,      0},
   ```
   Or put it in row 1 under another page to reach it by swiping up, or in row -1 above it to reach it by
   pulling down. Give such a page a visible sign on the page it hangs from (like Home's pull-tab for the Cat
   page): nobody finds a hidden swipe by themselves.
5. **Build** (`cmake --build build -j`). New files are found automatically, on the board too.
   Try it in the simulator.

The swipe directions and page dots are worked out from the layout for you. Columns must not have gaps.

While the pages slide, `ui.cpp` draws each page on screen once into a picture (a snapshot, 434 KB) and slides
the picture instead (two at most: "on screen" means inside the tileview, which the dimmed screen's burn-in shift
moves a few pixels), because redrawing whole pages every frame is too slow on the board. The page's widgets are
hidden until the pages stop, so nothing on a page moves during a swipe. That is why `create()` gets a box
inside the tile rather than the tile itself: it can be hidden in one go.

If you get `'my_page' was not declared in this scope`, step 3 is missing. If you get
`multiple definition of template_page`, step 2 is missing.

## Adding an overlay

Same idea, with an `Overlay` instead of a `Page` (see [overlays/progress.cpp](../../src/ui/overlays/progress.cpp)):

1. Create `src/ui/overlays/my_overlay.cpp` with `create(lv_obj_t* layer)` and `refresh()`.
2. At the bottom:
   ```cpp
   const Overlay my_overlay = {
       .name = "My overlay",
       .create = create,
       .refresh = refresh,
       .on_open = on_open,       // optional: reset things each time it opens
       .auto_close_ms = 10000,   // optional: close by itself after 10 s
   };
   ```
3. Declare it in `page.hpp` (`extern const Overlay my_overlay;`) and add it to `kOverlays` in `page_list.cpp`.
4. Open it from a button: `on_click(button, [] { open_overlay(my_overlay); });`
   Close it with `close_overlay(my_overlay);`.

The framework makes the black full-screen layer, hides and shows it, and only calls `refresh()`
while it's open. Opening one overlay closes any other. An overlay with `.show_when` (like Alarm
ringing) opens and closes by itself instead, following the game.

## The toolkit

Everything here is declared in [page.hpp](../../src/ui/page.hpp) and [widgets.hpp](../../src/ui/widgets.hpp).

### Talking to the game
| | |
| :--- | :--- |
| `game()` | The game. Call actions (`game().drink(now())`) and read data (`game().state.wallet.coins`). |
| `now()` | The current time, to pass to the game. |
| `hw()` | The device: `speech_begin()`, `calibrate_motion()`, `tone(...)`. |

### Making widgets
| Function | Makes |
| :--- | :--- |
| `label(parent, font, color, "text")` | Text. Fonts: `&lv_font_montserrat_14`, `_16`, `_20`, `_28`, `_48`. |
| `button(parent, "text", color, w, h)` | A rounded button. Change its text with `set_text(button_label(b), ...)`. |
| `button_fill(button, fill, text_color)` | Recolour a button (e.g. a "selected" look). |
| `sprite(parent, "icon_heart", scale)` | A picture from `assets/sprites/`. Change it with `set_sprite`. |
| `ring(parent, size, width, start, end, color)` / `page_ring(parent, color)` | A progress arc: `lv_arc_set_value(ring, 0..100)`. |
| `bar(parent, w, h, color)` | A progress bar: `lv_bar_set_value(bar, 0..100, LV_ANIM_OFF)`. |
| `make_switch(parent)` | An on/off switch: `set_switch(sw, on)`, `on_toggle(sw, ...)`. |
| `backdrop(parent, diameter)` | A dark disc to sit a sprite on. |
| `page_title(parent, "Title")` | The title at the top of a page. |
| `container(parent)` | An invisible full-screen box, to show or hide a group of widgets together. |

### Placing widgets
Use LVGL directly: `lv_obj_align(widget, LV_ALIGN_CENTER, x, y)` puts the widget's centre `x`
pixels right and `y` pixels down from the middle of its parent. Other anchors:
`LV_ALIGN_TOP_MID`, `LV_ALIGN_BOTTOM_MID`, `LV_ALIGN_LEFT_MID`, `LV_ALIGN_TOP_LEFT`... (negative
`x`/`y` go left/up). `lv_obj_center(widget)` centres it.

Keep things within about 190 px of the centre, or the round screen will cut them off.

### Changing widgets (in `refresh`)
| | |
| :--- | :--- |
| `set_text(label, "%d of %d", a, b)` | printf-style text (only redraws if it changed) |
| `set_text_color(label, colors::alert)` | text colour |
| `show(widget, true/false)` | show or hide |
| `set_flashing(widget, true/false)` | blink it about once a second, to say "this needs you" (ignored reminders, overdue tasks) |
| `ring_chevrons(parent, ring)` / `set_chasing(chevrons, true/false)` | chevrons (> > >) along a ring that light up one after another clockwise, to say "this is running" (an activity session) |
| `colors::water`, `colors::dim`, ... | the palette, in `widgets.hpp` |

### Reacting to touches
Each takes a lambda (a small unnamed function, see the [C++ guide](Cpp_guide.md#lambdas)).
**After it runs, the screen refreshes by itself**, so you never need to call refresh yourself.

| | |
| :--- | :--- |
| `on_click(widget, [] { ... })` | a tap |
| `on_click_and_repeat(widget, [] { ... })` | a tap, repeating while held: for `-`/`+` buttons |
| `on_hold(widget, "Hold to delete", [] { ... })` | a long press; a quick tap shows the hint |
| `on_stroke(widget, 140, [] { ... })` | a finger stroking 140 px across it (petting) |
| `on_toggle(sw, [](bool on) { ... })` | a switch flipped |
| `on_lv_event(widget, LV_EVENT_PRESSED, [] { ... })` | any other LVGL event |

To use a variable inside the lambda, list it in the brackets: `[i] { tap_row(i); }`.

### Moving around and feedback
| | |
| :--- | :--- |
| `go_to(tasks_page)` / `go_home()` | change page |
| `open_overlay(progress_overlay)` / `close_overlay(...)` | open or close an overlay |
| `toast("Saved!")` | a pop-up message |
| `toast_undo("Glass 2 of 8", [] { game().undo_drink(now()); })` | a pop-up with an Undo button. What the tap earned (the `Earned` events `update()` hands out after it) is added as a second line, "+5 XP +1 coin" |
| `toast_action("Walk: 30 min saved")` | for a pop-up a game event shows (in `notifications.cpp`, `action = true`) that is still an action's own: it gets the second line too |
| `sound("reward")` | a sound effect (the list is in `sound.cpp`) |
| `format("%d min", n)` | printf into a `std::string` |
| `clock_text(minute)` / `date_text(day)` | `"17:05"` / `"3 Mar"` |

## How refreshing works

[ui.cpp](../../src/ui/ui.cpp) holds the machinery. `ui::update()` runs every second (from
`app.cpp`), after every tap (from the `on_click`-style helpers) and when you change page:

1. Take the game's new events. For each one, `show_notification` (`notifications.cpp`) shows its
   pop-up and plays its sound, and every page's `on_event` gets a look.
2. Refresh the pages: only the one on screen and its neighbours (you see those while swiping).
   A page in row 1 or row -1 is only refreshed while you're in its column.
3. Refresh any open overlay, and keep the alarm sound going while the alarm rings.
   Show the quiet-hours moon at the top of the screen while `Game::quiet_hours()` is true. It sits on
   LVGL's system layer, so it stays above every page, overlay and pop-up.
4. While the screen is dimmed, move everything a few pixels once a minute (against AMOLED burn-in).

## The daily ceremonies

The first time someone wakes the screen (from dimmed or off, by a touch or picking it up; not a reminder
lighting it up) in a part of the day, the cat presents that part's
ceremony: the **Morning card** (today's quests) from 07:00, the evening **Wrap-up** (the day's goals, coins and
the streak flame) from 21:00, and on Sundays the week's **Report card** instead of the wrap-up.
`present_ceremony()` in [ui.cpp](../../src/ui/ui.cpp) opens it; the game decides which one belongs to the time
(`Game::ceremony`, `Game::recap_time`) and what they show (`day_summary`, `week_report`). None opens over an
overlay you left open.

The morning card is shown once a day. The evening recap (wrap-up or report card) comes back on every wake until
it is dismissed with its own button ("Good night" / "See you next week", which call `dismiss_evening_recap()`),
up to 04:00. At 21:00 it also comes up by itself if the screen is on and showing Home. After midnight its title
says it is yesterday's recap (or last week's report). From 21:00 to 04:00 a small recap button left of Home's chip
opens it again (`show_evening_recap()`). Which ones were shown or dismissed is only kept until the device restarts.

## Celebrations

A big moment (a quest done, a level-up, a Perfect Day, a boss beaten, a weight milestone, a plan week on
target, a mystery gift opened or boss loot) gets its own animation and tune, drawn above everything by
[celebration.cpp](../../src/ui/celebration.cpp): a banner with a heading over the message, plus sparkles,
falling coins, confetti, the boss being knocked out, floating hearts, or a present that wobbles and opens. They queue up and play in turn, and take
no touches. While the screen is dimmed the message shows as a plain pop-up instead. Which event gets which
celebration is a column in `notifications.cpp` (below); the cat on Home also reacts in its own way.

## The dimmed screen

`app.cpp` decides whether the screen is awake, dimmed or off, and calls `ui::set_screen`. While it is
dimmed or off, `screen_dimmed()` (in `page.hpp`) is true: the background pictures and page dots are hidden,
and a page can show a calmer face. Home hides everything but the cat, its icon and a grey, drifting clock.
Hidden widgets take no touches, so the first touch on the dimmed face just wakes the screen.

## Pop-ups and sounds for game events

[notifications.cpp](../../src/ui/notifications.cpp) is a table with one line per event:

```cpp
    {EventType::LevelUp,     "Level up! Now level {value}",   "fanfare"},
    {EventType::QuestDone,   "Quest done: {text}",            "reward"},
    {EventType::Drank,       nullptr,                         "drink"},
```

Change the words or the sound there. `{value}` and `{text}` are filled in from the event (see
`game/events.hpp` for what each event carries). `nullptr` means "none". Add `true` at the end of a line
to light the screen up for that pop-up (the reminders do), so it can be read from across the desk.
A big moment adds a celebration and a heading after that:

```cpp
    {EventType::LevelUp, "Now level {value}", "levelup", false, Celebration::LevelUp, "Level up!"},
```

The banner then shows the heading over the message instead of a pop-up, and the sound plays when the
celebration starts (see "Celebrations" above).

Sound effects are short tunes of beeps in [sound.cpp](../../src/ui/sound.cpp). To use a real
recording instead, put a WAV file named after the sound in `src/audio/` (e.g. `src/audio/fanfare.wav`).
A recording from the memory card is loaded the first time its sound plays (beeps until then). The alarm's (1 MB) is
only in memory from 5 minutes before the alarm until it stops ringing or snoozing, and while Settings shows
(its volume preview): `keep_alarm_clip()` in `sound.cpp`, with `Game::alarm_near()`.

Reminders (water, vitamins, weigh-in, activity, tasks) all use the `notify` chime, which has its own volume
(Settings > Reminders). To give it a real sound, add `src/audio/notify.wav`. During quiet hours (22:00 - 09:00)
`sound()` plays nothing except the alarm; the Settings volume preview still plays.

## Adding a setting

[settings.cpp](../../src/ui/pages/settings.cpp) is a scrolling list. A `-`/`+` row takes three lines:

```cpp
static SettingRow s_bedtime;                                      // with the other widgets

s_bedtime = stepper_row(s_list, "Bedtime", 15,                    // in create(): name, step
                        [](int step) { game().set_bedtime(game().state.bedtime + step); });

set_text(s_bedtime.value, "%s", clock_text(game().state.bedtime).c_str());   // in refresh()
```

The game needs the setting too: a field in `State` (saved in `save.cpp`) and a `set_bedtime()`
function that keeps the value in range. See [Game.md](Game.md#how-to).

## Sprites

Sprites are PNG files in `assets/sprites/`. `art/` holds the finished art and wins over
`placeholder/` when both have the same name. At build time `tools/png2c.py` turns them into C
arrays. Refer to one by its file name without `.png`: `sprite(tile, "icon_heart", 2)`.

The cat's sprites are named `cat_<mood>_s<body stage>`, e.g. `cat_happy_s2`. Build the name with
`cat_sprite("happy", stage)`. The streak flame comes in three sizes, `icon_flame_1` to `_3`: pick one with
`flame_sprite(streak)`. The moods are idle, happy, active, sleep, sad, sick, and the four sad faces for
an ignored reminder: thirsty (water), heavy (weigh-in), unwell (vitamins) and restless (activity).

**LVGL never scales a sprite at run time** (it is slow on the board). `scale` is 1 or 2, and `png2c.py` stores
each size ready-made: a cat is stored at 192 px (scale 2) and 128 px as `<name>_half` (scale 1); an icon or
boss is stored as-is (scale 1) and doubled as `<name>_2x` (scale 2). `sprite()` and `set_sprite()` pick the
right one. Draw cat art at 128 or 256 px; `png2c.py` makes both sizes with nearest-neighbour. 192 px is 1.5× the
128 px art, so every other art pixel is repeated (or, from 256 px art, dropped) rather than blurred.

**Where a sprite comes from** ([assets.cpp](../../src/ui/assets.cpp)): built into the firmware, or from the asset
pack on the memory card (Platform.md, "The build"). `sprite()` and `set_sprite()` ask `assets::find_sprite()`.
A sprite from the pack is read on the storage task, never while LVGL draws; until it arrives the image already has
its size (the pack knows it) and `set_sprite()` keeps the old picture, then a timer gives it the new one. The pack's
sprites stay in PSRAM while an image shows them; others are dropped, oldest first, past 256 KB (never one found
in the last second: the image that asked may not hold it yet). An image holds its new picture before letting the old
one go. Only the pages near the one showing hold their backgrounds, 424 KB each (`ui.cpp`, "Backgrounds near the
page"): its column and the columns either side. The others are read again when their page comes near. Without a card only
the built-in set exists: backgrounds are black and a cat shows its idle pose for every mood. A sprite name the
art doesn't have at all still logs a warning (and fails the smoke test).

Indexed pictures (I4/I8) are small in flash but slow to draw, because LVGL decodes them on every redraw. So when
a sprite at least 128 px wide is shown, `widgets.cpp` makes an RGB565A8 copy of it in RAM (about 111 KB for a
192 px cat) and draws that instead. It keeps at most 4 copies and frees the oldest unused one.

### Page backgrounds

A sprite named `view_*` is a full-screen scene (drawn 1:1; `png2c.py` scales the 224 × 224 art to the 466 px screen at build time). Give a page one with
`.background = "view_activity"` in its `Page`; the framework draws it behind the page's widgets
(`background()` in `widgets.hpp`). `png2c.py` stores these as RGB565 so LVGL draws them straight from
flash (an indexed image would be decoded into a 196 KB copy in RAM on every draw), and darkens them by
`BACKGROUND_BRIGHTNESS` so the text stays readable. About 434 KB of flash each; pages can share one.

## Seeing your page without clicking around

The simulator can run a script and save screenshots. Coordinates are screen pixels (0..465):

```bash
./build/tamagotchi_sim --headless --fresh --save /tmp/test.txt --start "2026-12-14 10:30" \
  --script "wait 500; tap 233 437; drag 100 233 400 233 300; wait 800; tap 233 349; wait 300; shot newtask.bmp"
```

`drag 100 233 400 233 300` swipes right, which shows the page to the **left**. The first tap skips a new game's tutorial. See the main README for all the commands.
