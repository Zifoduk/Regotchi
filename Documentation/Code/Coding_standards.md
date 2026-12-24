# Coding rules and standards

The rules this codebase follows. Keep to them when you change or add code, so every file
reads the same way and stays easy to maintain. The existing code already follows all of them:
when in doubt, copy what a neighbouring file does.

Rules marked **must** protect behaviour or saved data. The rest keep the code consistent.

---

## 1. Architecture

**1.1 The game never draws; the UI never decides.** (must)
Rules (rewards, stats, streaks, what counts as "done") live in `src/game/`. The UI only
shows them and calls them. `src/game/` must never include LVGL, `ui/` or `hal/` headers.

```cpp
// Wrong: a page working out a game rule
int coins = game().state.wallet.coins + 5;
// Right: the page asks the game to act, the game decides the reward
game().drink(now());
```

**1.2 Change game data only through `Game`'s functions.** (must)
Pages may *read* `game().state`, but never write to it. Actions give rewards, record events and
set `needs_save`. Writing to the state directly skips all three.

```cpp
game().state.water_goal = 10;   // wrong
game().set_water_goal(10);      // right
```

**1.3 Only `platform/` knows the hardware.** Everything a device provides goes through
`hal::Platform` (`src/hal/hal.hpp`). The same `src/` must build for the simulator and the board.

**1.4 The game never reads a clock.** Every game function that depends on time takes
`Time now` as a parameter. This keeps the game testable.

---

## 2. Where code goes

| Kind of code | Goes in | Rule |
| :--- | :--- | :--- |
| A game rule | `src/game/features/<feature>.cpp` | One file per feature. Group its functions in `game.hpp` under `// ---- Feature (features/<file>.cpp)`. |
| Saved data | `src/game/state.hpp` | Grouped by feature. Also add it to `save.cpp` (see section 5). |
| A tunable number | `src/game/balance.hpp` | Every number a designer might change. Explain it in `Documentation/Decisions.md`. |
| Something that "happened" | `src/game/events.hpp` | Comment what `value` and `text` hold. |
| A page | `src/ui/pages/<page>.cpp` | One file per page, started from `page_template.cpp`. |
| A full-screen pop-up | `src/ui/overlays/<overlay>.cpp` | One file per overlay. |
| Where pages sit | `src/ui/page_list.cpp` | The only place pages are placed or ordered. |
| A pop-up message or sound for an event | `src/ui/notifications.cpp` | One table line per event. No event messages anywhere else. |
| A widget or helper used by more than one page | `src/ui/widgets.hpp/.cpp` | A helper used by only one page stays `static` in that page. |
| A colour | `ui::colors` in `widgets.hpp` | No `lv_color_hex(...)` in pages, except in an LVGL recolour string. |

**2.1 A page or overlay depends only on `ui/page.hpp`** (plus a game header it needs, e.g.
`task_parse.hpp`). It never includes another page's file.

**2.2 Pages talk to each other through `page.hpp`.** To jump to another page, use
`go_to(other_page)`. If one page needs something special from another, declare one function
for it in `page.hpp` under "Extra things one page offers another" (like `settings_scroll_to_plan()`).

**2.3 New folders need adding to both CMake files** (`CMakeLists.txt` and
`platform/esp32/main/CMakeLists.txt`). New files in existing folders are found automatically,
so don't list individual files.

---

## 3. Naming

| Thing | Style | Examples |
| :--- | :--- | :--- |
| Files | `snake_case` | `weight_plan.cpp`, `task_parse.hpp` |
| Functions and variables | `snake_case` | `take_next_vitamin()`, `glasses_before` |
| Types (`struct`, `class`, `enum class`) | `PascalCase` | `DayLog`, `WeekAverage`, `PlanMode` |
| `enum class` values | `PascalCase` | `Mood::Happy`, `EventType::TaskDue` |
| Constants | `k` + `PascalCase` | `kRewardGlass`, `kChartDays`, `kMaxSeconds` |
| File-level (`static`) variables | `s_` + `snake_case` | `s_cat`, `s_chosen_type`, `s_hide_at` |
| Namespaces | lower case | `pet`, `pet::balance`, `ui`, `ui::colors`, `hal` |
| Page / overlay objects | `<name>_page` / `<name>_overlay` | `tasks_page`, `progress_overlay` |
| A feature's once-a-second check | `tick_<feature>` | `tick_alarm`, `tick_vitamins` |
| Settings changes | `set_<thing>` | `set_water_goal`, `set_plan_pace` |
| Undo of an action | `undo_<action>` | `undo_drink`, `undo_task` |

**3.1 Use whole words.** Write `state`, `today`, `session`, `minutes`, not `st`, `l`, `s`, `m`.
Very short names are fine only as loop counters (`i`) or a day number `d` in short functions.

**3.2 Name units when they aren't obvious.** Write `_ms`, `_minute`, `_day`, `kg`:
`auto_close_ms`, `due_minute`, `start_day`, `goal_kg`.

**3.3 No global variables.** Use file-level `static` variables (`s_...`) or put the data in `State`.

**3.4 Event types say what happened** (`Drank`, `TaskDone`, `LevelUp`) or what is due (`VitaminDue`).

---

## 4. Game code (`src/game/`)

**4.1 The shape of an action.** Actions follow this order:

```cpp
void Game::drink(Time now) {
  tick(now);                                   // 1. catch up first (new day, reminders)
  int d = day_of(now);
  DayLog& today = edit_day(d);                 // 2. change the state
  today.glass_minutes.push_back(day_minute(now));
  earn(Source::Glass, d);                      // 3. reward (balance::kSources says what it pays)
  emit(EventType::Drank, today.glasses());     // 4. tell the UI
  check_goals(now);                            // 5. quests, Perfect Day, body shape
}
```

Settings changes (`set_...`) are simpler: keep the value in range and set `needs_save = true`.

**4.2 Every action that gives a reward can be undone exactly.** Its `undo_...` calls `unearn()` with the
same `Source` (and the same amount, for a source whose amount varies), then `recheck_goals()`. (must)

**4.3 Questions are `const`.** A function that only works something out (`stats`, `plan`,
`tasks_today`) is marked `const` and never changes the state.

**4.4 No magic numbers in rules.** Any number that sets a reward, goal, limit or time goes in
`balance.hpp` and is written `balance::kName`. Small fixed facts are fine where they are used:
`24 * 60` minutes, `7` days in a week, `* 10` for tenths of a kilogram.

**4.5 Check inputs at the edge.** Actions take care of bad input themselves (an index out of
range, a weight outside 20–400 kg, a goal outside its range) and return early. Callers don't
have to check.

**4.6 Use `std::clamp(value, low, high)` only when `low <= high` is guaranteed.** Where it isn't
(the goal weight may be above the start weight), use `std::max(low, std::min(high, value))`.

**4.7 Time.** Use game days (`day_of`) and `day_minute` for anything inside one game day.
Use `minute_of_day` only for the clock face and the alarm (calendar days).

**4.8 Every new rule gets a test** in `tests/test_core.cpp`, written as `TEST(what_it_checks) { ... }`.

---

## 5. Saved data (must)

The device keeps its save through firmware updates. A broken save loses the user's history.

**5.1 Every field in `State` (and `DayLog`) is saved and loaded** in `save.cpp`.

**5.2 Only add values to the end of a line, or add a new line with a new key.** Never remove,
reorder or change the meaning of an existing value.

**5.3 A newly added value must be optional when loading**, because older saves don't have it:

```cpp
if (!(in >> l.activity_xp)) in.clear();  // older saves have no activity_xp
```

**5.4 Free text (names, titles) is always the last thing on its line.**

**5.5 Raise `kSaveVersion` only to change what an existing value means, and convert old saves.**
Add a step to `upgrade()` in `save.cpp` and a save of the new version to `tests/saves/`
(see [Game.md](Game.md#changing-the-meaning-of-a-saved-value)). A save with an unknown version can't be
loaded: the user starts a new game, and the old save is only kept as the backup.

**5.5a The one exception: version 2 started the game again.** A version 1 save is read only for its device
settings (and makes the new cat a founder's); everything else starts fresh (`fresh_start_from()` in `save.cpp`,
Economy/Overhaul_plan.md section 8). From version 2 on, the rules above hold again.

**5.6 Never edit or delete the saves in `tests/saves/`.** They stand for saves on devices in the field.

**5.7 Check** with the `save_round_trip` and `old_saves_still_load` tests, and by loading an existing
`sim_save.txt` in the simulator.

---

## 6. UI code (`src/ui/`)

**6.1 Every page and overlay file has the same layout,** in this order (see `page_template.cpp`):

```cpp
// Comment: what the page shows and what you can do on it.
#include "ui/page.hpp"

namespace ui {

// constants (kName)
// ============================================================ Widgets
// static lv_obj_t* s_...   (only widgets that refresh() or a handler changes)
// ============================================================ Page state
// static ... s_...         (things the page remembers that aren't game data)
// helper functions (static)
// static void create(lv_obj_t* tile)
// static void refresh()
// static void on_event(const pet::Event& event)    (optional)
// const Page <name>_page = {.name = ..., .create = create, .refresh = refresh};

}  // namespace ui
```

**6.2 `create()` builds; `refresh()` updates.** Create every widget once in `create()`,
including ones that are only sometimes visible (hide them with `show(widget, false)`).
Never create widgets in `refresh()`. The only exception is short-lived effects that delete
themselves, like the floating hearts.

**6.3 `refresh()` only reads the game.** It never calls a game action, plays a sound or shows a toast.
It runs every second and must be cheap.

**6.4 Use `set_text(...)`, not `lv_label_set_text`, for text that changes.** `set_text` skips
redrawing when nothing changed.

**6.5 Handle touches with the helpers:** `on_click`, `on_click_and_repeat`, `on_hold`, `on_stroke`,
`on_toggle`, `on_lv_event`. Don't call `lv_obj_add_event_cb` from a page, and don't call
`update()` from a handler: the helpers refresh the screen for you. Call `update()` yourself only
from a timer.

**6.6 Keep handlers short.** A lambda of a few lines is fine. Anything longer becomes a named
`static` function in the file (`drink()`, `save()`, `tap_row(row)`). A handler captures only what it
needs, by value: `[row]`, `[id]`. Never use `[&]` in a handler: it runs later, after the local
variables it points to are gone. (`[&]` is fine in a helper lambda that runs straight away, like
`rectangle` in `new_task.cpp`.)

**6.7 Use the shared building blocks** from `widgets.hpp` (`button`, `label`, `page_title`,
`container`, `ring`, `bar`, `make_switch`...) and the `colors::` palette, so all pages look alike.
Use LVGL directly (`lv_obj_align`, `lv_obj_set_style_...`) for placement and one-off styling.

**6.8 Fit the round screen.** Keep widgets within about 190 px of the centre. Page titles use
`page_title()`; leave the bottom gap clear for the page dots.

**6.9 Fonts:** `&lv_font_montserrat_14` hints and small print, `_16` normal text and buttons,
`_20` titles, `_28` big headings, `_48` big numbers (clock, timer, weight).

**6.10 Wording.** Messages are short and friendly, in sentence case, with no full stop at the end:
`"Weight logged"`, `"Hold to discard this activity"`. Use `-` (with spaces) as a separator in
summary lines: `"Today 12 / 30 min  -  streak 2"`. Messages for game events go in
`notifications.cpp` (rule 2).

**6.11 Text helpers:** use `format(...)` to build a `std::string`, `clock_text(minute)` for times
and `date_text(day)` for dates. Pass a `std::string` to `%s` as `.c_str()`.

---

## 7. C++ style

**7.1 Language:** C++20 on the desktop; the board uses a newer standard. Use only features the
desktop build accepts. The code uses designated initializers (`.name = ...`), lambdas and
`std::` containers. Keep it simple: no templates, inheritance (apart from `hal::Platform`),
exceptions or macros in new code.

**7.2 Formatting:**
- 2 spaces to indent, no tabs.
- Lines at most **120** characters.
- `{` on the same line as `if`, `for`, functions and structs.
- A one-line `if` may skip the braces: `if (index < 0) return;`
- `public:` / `private:` are indented one space.
- Close a namespace with a comment: `}  // namespace ui`.
- Pointers and references stick to the type: `lv_obj_t* widget`, `const DayLog& today`.

**7.3 Headers:** start with a comment saying what the file is for, then `#pragma once`. Put
declarations in headers and code in `.cpp` files. The exceptions are one-line `inline`
helpers and constants.

**7.4 Include order:** the file's own header first (if it has one), then standard library headers
`<...>`, then project headers `"..."`, each group in alphabetical order, separated by a blank line.
Project paths start from `src/`: `#include "game/game.hpp"`.

**7.5 Namespaces:** game code in `pet` (numbers in `pet::balance`), UI code in `ui`, device
interface in `hal`, board code in `board`. Never write `using namespace` in a header. In UI code,
write `pet::` in full (`pet::Task`, `pet::day_of`). A short alias such as
`namespace balance = pet::balance;` is fine inside a `.cpp` that uses it a lot.

**7.6 Prefer:**
- references (`DayLog&`) over pointers. Use a pointer only when "nothing" is a valid answer, and then return `nullptr`.
- returning a small struct over "out" parameters (`WeekAverage weekly_average(day)`, not `float avg(int, bool*, float*)`).
- `std::string` over `char` buffers. `std::vector` over raw arrays unless the size is fixed.
- `const` for anything that doesn't change, and `const` references for parameters you only read.
- `nullptr` over `0` or `NULL`. `enum class` over plain `enum`. A plain `enum` is fine for indexes into a table (see `goals.cpp`).

**7.7 No `new` / `delete` in pages or game code.** The only manual memory is inside the
`widgets.cpp` event helpers, which free it when the widget is deleted.

**7.8 Numbers:** multiply before dividing with whole numbers (`100 * done / total`). Write
float constants with `f` (`0.5f`), and convert with `(int)` / `(float)` where it's needed.

**7.9 Comments explain *why* and *what for*, in plain English.** Each file starts with a short
comment on what it does. Each non-obvious function has a line above it. Don't comment what the
code already says (`i++; // add one to i`).

**7.10 No warnings.** The build uses `-Wall -Wextra`. Fix every warning, in the simulator and
the firmware build.

---

## 8. Before you commit

- [ ] `cmake --build build -j` builds with **no warnings**
- [ ] `ctest --test-dir build` passes (the unit tests and the smoke test), and new game rules have tests
- [ ] you have looked at the change in the simulator (or at the smoke test's screenshots in `build/smoke/`)
- [ ] if you changed what is saved: an old `sim_save.txt` still loads (section 5)
- [ ] if you changed a number in `balance.hpp`: `Documentation/Decisions.md` is updated
- [ ] if you added a page, overlay or feature: the docs in `Documentation/Code/` still describe it
- [ ] `tools/esp32.sh build` builds, if you touched `platform/esp32/` or CMake
