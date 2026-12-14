# C++ used in this project

A quick reference to the C++ in this codebase, with examples from it. It covers what you need to
read and change this code, not the whole language.

## Files: `.hpp` and `.cpp`

- A **header** (`.hpp`) *declares* things: "there is a function `drink` that takes a `Time`".
- A **source file** (`.cpp`) *defines* them: the code inside the function.
- `#include "game/game.hpp"` pastes a header in, so this file knows those names.
  Paths are relative to `src/`.
- `#pragma once` at the top of a header stops it being pasted twice.

Each `.cpp` is compiled on its own, then the *linker* joins them. That's why a page must be declared in
`page.hpp` (so `page_list.cpp` knows it exists) and defined in its own `.cpp`.

## Namespaces

A namespace is a family name that keeps names from clashing:

| Namespace | Holds |
| :--- | :--- |
| `pet::` | the game (`pet::Game`, `pet::day_of`) |
| `pet::balance::` | the tunable numbers (`balance::kRewardGlass`) |
| `ui::` | the screens (`ui::toast`, `ui::colors::water`) |
| `hal::` | the device interface (`hal::Platform`, `hal::Motion`) |
| `std::` | the C++ standard library (`std::string`, `std::vector`) |

Inside `namespace ui { ... }` you can write `toast(...)` instead of `ui::toast(...)`.

## Variables and types

| | |
| :--- | :--- |
| `int` | a whole number: `int glasses = 3;` |
| `float` | a number with decimals: `float kg = 70.5f;` (the `f` makes it a float) |
| `bool` | `true` or `false` |
| `uint8_t`, `uint32_t` | whole numbers of an exact size, never negative (8 or 32 bits) |
| `pet::Time` | seconds, as a big whole number (`int64_t`) |
| `const char*` | a piece of fixed text, like `"Hello"` |
| `std::string` | text you can build and change: `"Done: " + task.title` |
| `auto` | "work the type out for me" |

**Integer division drops the remainder**: `7 / 2` is `3`. That's why percentages are written
`100 * done / total`, not `done / total * 100` (which would be 0).
`(float)x` turns `x` into a float; `(int)x` drops the decimals.

## `const`

`const` means "this won't change".

- `const int kMaxRows = 4;`: a constant. Names starting with `k` are constants by convention.
- `constexpr`: a constant the compiler knows while compiling (used in `balance.hpp`).
- `Stats stats(Time now) const;`: a member function marked `const` promises not to change the
  object. All the game's "questions" are `const`.

## References `&` and pointers `*`

A **reference** is another name for an existing thing. Changing it changes the original:

```cpp
DayLog& today = edit_day(d);   // `today` IS that day's log, not a copy
today.pets++;                  // so this changes the real log
```

`const DayLog& log = day(d);` is a reference you can only read. It's quick (no copy) and safe.

A **pointer** holds the *address* of something, or `nullptr` (nothing):

```cpp
const Task* task = game().next_task(now());   // may be nullptr if there is none
if (task) { ... task->title ... }             // -> reaches through a pointer
```

`lv_obj_t*` is a pointer to an LVGL widget. LVGL creates widgets and gives you pointers to them.
`&home_page` is "the address of home_page"; `*s_chip_opens` follows a pointer back to the thing.

## `struct` and `class`

Both group data (and functions) together. A `struct` is used for plain data (`DayLog`, `Task`);
`Game` is a `class` with `public:` parts anyone can use and `private:` helpers only its own
functions can call.

```cpp
struct Task {
  int id = 0;             // = 0 is the starting value
  std::string title;
};
Task task;
task.title = "Call mum";  // . reaches a member
```

`void Game::drink(Time now) { ... }` defines the function `drink` *belonging to* `Game`. Inside it,
`state` means this game's `state`.

## `enum class`

A fixed list of named choices:

```cpp
enum class Mood { Idle, Happy, Active, Sleep, Sad, Sick };
if (mood == Mood::Sleep) ...
```

## `static`

Two meanings, both used a lot:

- **Outside a function**, `static` means "private to this file". Every page has its own
  `static void create(...)` and `static lv_obj_t* s_title;` without clashing with other pages.
  (The `s_` prefix is a reminder that it's a file-level variable.)
- **Inside a function**, `static` means "made once, kept between calls":
  `static const char* const kMonths[] = {...};`

## `extern`

`extern const Page home_page;` says "this exists, but it's defined in another file". It lets
`page_list.cpp` use pages defined in `pages/*.cpp`.

## Lists: `std::vector` and `std::map`

```cpp
std::vector<Task> tasks;              // a list that grows
tasks.push_back(task);                // add to the end
tasks.size();                         // how many
tasks[0];                             // the first one
for (const Task& task : tasks) {...}  // loop over every item ("range-for")

std::map<int, DayLog> days;           // a lookup table: day number -> log
days[d];                              // the log for day d (creates an empty one if missing)
days.find(d) == days.end()            // true if there is no log for day d
```

Plain arrays are used for fixed-size lists: `lv_obj_t* s_rings[4];`.

## Lambdas

A lambda is a small unnamed function written right where it's needed. The pages use them
for "what happens when this is tapped":

```cpp
on_click(button, [] { game().drink(now()); });
//               ^^ the capture list: which outside variables the code may use
//                  ^^^^^^^^^^^^^^^^^^^^^^^^ the code, run on every tap
```

To use a local variable inside, **capture** it by listing it in the brackets:

```cpp
for (int row = 0; row < kRows; row++)
  on_click(s_rows[row], [row] { tap_row(row); });   // each button remembers its own row
```

A lambda can take parameters too: `on_toggle(sw, [](bool on) { game().set_sound(on); });`.

`std::function<void()>` is a type that can hold any function or lambda that takes nothing and
returns nothing. `Action` in `widgets.hpp` is a short name for it.

## Function pointers and the `Page` struct

A struct member can hold a function:

```cpp
struct Page {
  const char* name;
  void (*create)(lv_obj_t* tile);   // "create" is a pointer to a function taking an lv_obj_t*
  void (*refresh)();
};
```

The page fills them in with *designated initializers* (the `.name =` style, from C++20):

```cpp
const Page tasks_page = {.name = "Tasks", .create = create, .refresh = refresh};
```

and the UI calls them later with `place.page->refresh();`.

## printf-style formatting

`set_text`, `format` and the debug printing use C's printf codes:

| Code | Prints | Example |
| :--- | :--- | :--- |
| `%d` | a whole number | `set_text(l, "%d glasses", 3)` → `3 glasses` |
| `%02d` | at least 2 digits, padded with 0 | `"%02d:%02d"` → `07:05` |
| `%.1f` | a float with 1 decimal | `"%.1f kg"` → `70.4 kg` |
| `%s` | text (a `const char*`) | `"%s taken", name.c_str()` |
| `%%` | a % sign | |

A `std::string` must be passed to `%s` as `.c_str()`. The number and types of values must match
the codes. The compiler warns you if they don't.

## Reading compiler errors

The first error is the one to read; the rest often follow from it.

| Message | Usually means |
| :--- | :--- |
| `'xyz' was not declared in this scope` | a typo, a missing `#include`, or a missing `extern` line in `page.hpp` |
| `undefined reference to ...` | declared but never defined (or the `.cpp` isn't being built) |
| `multiple definition of ...` | the same name defined in two `.cpp` files: rename one, or make it `static` |
| `no matching function for call to ...` | wrong number or types of arguments: check the declaration |
| `passing 'const ...' as 'this' argument discards qualifiers` | calling an action on something `const`, e.g. changing the game inside a `const` question |
| `expected ';' before ...` | a missing `;` on the line *before* the one mentioned |
