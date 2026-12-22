# The game (`src/game/`)

All the rules live here: how the cat feels, what each habit is worth, streaks, quests, the
weight plan, reminders. There is no drawing and no hardware in this folder, so it compiles
on its own and the tests in `tests/test_core.cpp` can check every rule.

## The `Game` object

There is exactly one `Game` (created in `app.cpp`). Pages get it with `game()`.
Open [game.hpp](../../src/game/game.hpp): it is the table of contents of the whole game.
It has three kinds of member:

| Kind | Examples | What it does |
| :--- | :--- | :--- |
| **State** | `game.state.water_goal`, `game.state.coins` | All the saved data ([state.hpp](../../src/game/state.hpp)). Read it freely. |
| **Actions** | `drink(now)`, `complete_task(id, now)`, `set_alarm(...)` | Change the state. They also give rewards, record events and set `needs_save`. |
| **Questions** | `stats(now)`, `mood(now)`, `plan(now)`, `tasks_today(now)` | Work something out from the state. They are `const`: they never change anything. |

Almost every function takes `now`, the current time. The game never looks at a clock
itself. That is what lets the tests say "it's 09:00 on day 3" and check what happens.

The functions are grouped by feature, and the comment above each group says which file holds
the code:

```cpp
  // ---- Water (features/water.cpp)
  void drink(Time now);
  bool undo_drink(Time now);
  void set_water_goal(int glasses);
```

`Game` is one class, but its function bodies are spread over several `.cpp` files. C++ allows
that: `void Game::drink(Time now) { ... }` can sit in any file that includes `game.hpp`.

## Time and days

[time_util.hpp](../../src/game/time_util.hpp). A `Time` is a number of seconds with your timezone
already applied.

- A **game day** runs from **04:00 to 04:00** (`balance::kDayStartHour`), so a glass of water at
  00:30 still counts for "today". `day_of(now)` gives the game day number (around 20800 in 2026).
- `day_minute(now)` is the minute within the game day. It keeps counting past midnight, so 00:30
  is `24*60 + 30 = 1470`. Use it for anything compared with a time of day inside one game day.
- `minute_of_day(now)` is the ordinary clock minute (0..1439). The clock face and the alarm use it.
- `weekday_of_day(day)`: 0 = Monday ... 6 = Sunday. `week_of_day(day)` numbers the weeks (for the boss).

## A day's log

Everything that happens on one game day is kept in a `DayLog` (`state.hpp`): glasses with their
times, vitamins taken, active minutes, tasks done, pets, coins earned, which quests are done...
The logs are stored in `state.days`, a `std::map` from day number to `DayLog`. Logs older than 60
days are deleted.

- `game.day(d)` reads a day (a read-only empty log if nothing happened).
- Inside the game, `edit_day(d)` returns a day's log to change, creating it if needed.

## Events

When something worth showing happens, the game records an **event** with `emit(...)`. The game
doesn't know or care what the UI does with it. The list of events and what their `value` and
`text` mean is in [events.hpp](../../src/game/events.hpp).

The UI collects them after every action and every second (`take_events()`), then:
- `ui/notifications.cpp` turns them into pop-up messages and sounds;
- the Home page's `on_event` makes the cat react.

## The tick

`Game::tick(now)` in [game.cpp](../../src/game/game.cpp) runs once a second (and at the start of
most actions). It:

1. notices a new game day: works out yesterday's streaks (`close_day`), deletes old logs, brings in
   a new weekly boss if it's a new week;
2. asks each feature to check its timers and reminders: `tick_water`, `tick_vitamins`, `tick_weigh_in_reminder`,
   `tick_tasks`, `tick_alarm`, `tick_activity`, `tick_activity_reminder`, `tick_focus`, `tick_pomodoro`. Each is in its feature's
   file. No reminder goes off during quiet hours (22:00 - 09:00): one set for 08:00 waits until 09:00;
3. moves the cat's body shape one step towards the 7-day average, if due (`update_body_stage`).

## Rewards

[features/rewards.cpp](../../src/game/features/rewards.cpp). Every good habit ends with:

```cpp
give_reward(d, balance::kRewardGlass);   // {xp, coins, boss damage}
```

`give_reward` adds the XP and coins, damages this week's boss (beating it gives a bonus reward and drops a
rare room item as loot) and levels you up as many times as the XP allows. Undoing an action calls
`take_back_reward(d, ...)` with the same reward, which takes it all back again.

Some rewards are never taken back by an undo: a quest done, a Perfect Day, a level gained and a beaten boss.
Mystery gifts hang off quests and Perfect Days for that reason, so they never need taking back either.

## The features

| File | What it covers | Main functions |
| :--- | :--- | :--- |
| `water.cpp` | Logging glasses of water, the hourly reminder, bonus glasses past the goal | `drink`, `undo_drink`, `is_bonus_glass`, `set_water_goal` |
| `vitamins.cpp` | Doses with times, reminders | `take_vitamin`, `take_next_vitamin`, `next_vitamin`, `vitamin_due` |
| `activity.cpp` | The live exercise timer | `activity_start/pause/resume/finish/discard`, `active_minutes_today` |
| `weight.cpp` | Weigh-ins, 7-day average, milestones, body shape | `log_weight`, `weight`, `weekly_average`, `update_body_stage` |
| `weight_plan.cpp` | The straight-line plan to your goal, your trend and the pace still needed | `plan`, `plan_kg_at`, `set_plan_mode/pace/target_day` |
| `tasks.cpp` | The to-do list and its reminders | `add_task`, `complete_task`, `undo_task`, `tasks_today`, `next_task`, `task_overdue` |
| `reminders.cpp` | Quiet hours, and which reminders have been ignored | `quiet_hours`, `ignored` |
| `task_parse.cpp` | Understanding a spoken task | `parse_task("call mum at five")` |
| `cat.cpp` | The four stats, mood, age, bond, petting | `stats`, `mood`, `life_stage`, `pet`, `play` |
| `focus.cpp` | The expedition that runs while an activity is timed, themed per activity type: checkpoints, the treasure and its souvenir, extra miles, personal bests | `focus_start`, `focus_abort`, `focus_discard`, `trail_next`, `checkpoint_count/seconds`, `souvenirs_found`, `expedition_theme` |
| `pomodoro.cpp` | Focus sessions: a pomodoro timer of focus rounds and breaks, the main-list tasks picked for a session or one round, and the session's expedition (round and task bonuses, the skip penalty, the report for Home) | `pomodoro_start/pause/resume/skip/continue/stop`, `pomodoro_set_task`, `pomodoro_tasks`, `pomodoro_check_in_task`, `pomodoro_bonus_on`, `dismiss_trip_report`, `set_pomodoro_...` |
| `alarm.cpp` | The alarm clock | `set_alarm`, `alarm_snooze`, `alarm_dismiss` |
| `rewards.cpp` | XP, levels, coins, weekly boss | `give_reward`, `take_back_reward`, `xp_for_next_level` |
| `room.cpp` | The cat's room: the shop, level unlocks, mystery gifts and boss loot. The item list `kRoomItems` is here; prices and unlock levels are in `balance::kItemPrices` | `buy_item`, `undo_buy`, `place_item`, `open_gift`, `next_unlock` |
| `goals.cpp` | Daily goals, quests, Perfect Day, streaks, and what the daily ceremonies show | `daily_goals_met`, `quests`, `check_goals`, `close_day`, `ceremony`, `day_summary`, `week_report` |

### How the cat feels

The four stats are never saved: [cat.cpp](../../src/game/features/cat.cpp) works them out fresh
from your habits every time `stats(now)` is called:

- **Hydration**: you should have drunk a growing share of your water goal between 08:00 and 21:00.
  You lose 25 points for every glass you are behind.
- **Energy**: today's active minutes plus half of yesterday's, measured against your goal.
- **Health**: you lose 20 points for every vitamin dose missed in the last 7 days.
- **Mood**: the share of today's tasks that are done, plus a bonus for petting.
- An overdue weigh-in multiplies all four by 0.85.

`mood(now)` turns the stats into one of Idle / Happy / Active / Sleep / Sad / Sick, which picks
the cat's sprite.

`cat_report(now)` explains them for the Cat page: the stats and mood, plus the numbers behind each stat (glasses
behind schedule, minutes still to move, doses missed this week, tasks and pets left) and what would raise it. For
health it looks ahead: how many days of taking every dose, today first, until the missed ones drop out of the
7-day window far enough for the cat to be well (`days_to_well`) and fully healthy (`days_to_full`).

### Reminders and ignored reminders

Each reminder sends an event (`WaterDue`, `VitaminDue`, `WeighInDue`, `ActivityDue`, `TaskDue`) that the UI
turns into a pop-up and the `notify` chime. If you let one slide, `ignored(now)` says so (all `false` in quiet
hours), and `mood(now)` shows its own sad face before any other mood except Active and Sleep:

| Reminder | When | Ignored after | Cat |
| :--- | :--- | :--- | :--- |
| Water | every hour on the hour from 09:00, while under the goal | 15 min with no glass that hour | Thirsty |
| Vitamins | each dose's time | 60 min | Unwell |
| Weigh-in | daily at `state.weigh_in_minute`, if not weighed today | 60 min | Heavy |
| Activity | daily at `state.activity_minute`, if the goal isn't met | 60 min with the goal unmet and no timer running | Restless |
| Tasks | the task's due time | 15 min: `task_overdue(task, now)` (the UI flashes it red) | (no face) |

The ignored states are worked out from the day's log and the reminder times, not saved. Only "this reminder has
gone off" is saved (`water_reminded`, `vit_reminded`, `weigh_reminded`, `activity_reminded`, `Task::reminded`).

### After every action: `check_goals`

Actions that count towards goals end with `check_goals(now)` ([goals.cpp](../../src/game/features/goals.cpp)).
It gives the daily check-in bond, ticks off any quest that is now done, rewards a Perfect Day
(all four goals) and updates the body shape.

## Saving

[save.cpp](../../src/game/save.cpp) writes the whole `State` as plain text, one line per record:

```
version 1
goals 8 30
progress 15 1 3 2
vitamin 540 Multivitamin
task 1 20801 660 -1 0 Call mum
day 20801 0 0 -1 0 0 3 0 1 0 0 1 0 0 630 615 0
```

In the simulator this is `sim_save.txt`, which you can open and read. On the board it lives in flash
(NVS). `app.cpp` saves about 2 seconds after anything changes (`needs_save`).

## How to...

### Change a number
Open [balance.hpp](../../src/game/balance.hpp), change it, and update the explanation in
`Documentation/Decisions.md`. Then run the tests: some check exact amounts and will tell you what moved.

### Add a new action
Say, "log a healthy meal":

1. In `game.hpp`, add `void eat_healthy(Time now);` to the right feature group (or a new group).
2. Write it in that feature's `.cpp` (or a new file in `features/`; new files are found automatically):
   ```cpp
   void Game::eat_healthy(Time now) {
     tick(now);
     int d = day_of(now);
     give_reward(d, balance::kRewardMeal);   // add kRewardMeal to balance.hpp
     emit(EventType::AteHealthy);            // add AteHealthy to events.hpp
     check_goals(now);
   }
   ```
3. Give the event a message and sound in `ui/notifications.cpp`.
4. Call it from a page: `on_click(button, [] { game().eat_healthy(now()); });`
5. Add a test in `tests/test_core.cpp`.

### Adding a saved field
Say `DayLog` needs `int meals`.

1. Add `int meals = 0;` to `DayLog` in `state.hpp`.
2. In `save.cpp`, write it **at the end** of the `day` line in `serialize()`.
3. In `deserialize()`, read it **only if it's there**, as `activity_xp` already does, because
   saves written by older firmware won't have it:
   ```cpp
   if (!(in >> l.meals)) in.clear();  // older saves have no meals
   ```
4. Run the tests (`save_round_trip` checks that everything survives a save and load).

Never reorder or remove values on an existing line. Old saves would load the wrong numbers.
Adding a value like this never needs a new save version.

### Changing the meaning of a saved value
Say the boss's HP is to be counted in tenths. A version 1 save still holds whole HP, so it must be converted
when it loads:

1. In `save.cpp`, raise `kSaveVersion` (1 → 2).
2. Add a step to `upgrade()` that turns a version 1 save into version 2:
   ```cpp
   case 1:  // version 2 counts the boss's HP in tenths
     s.boss.hp *= 10;
     s.boss.max_hp *= 10;
     break;
   ```
   `upgrade()` runs the steps in turn, so a version 1 save loaded by version 4 firmware goes 1 → 2 → 3 → 4.
3. Add a save written by the new firmware to `tests/saves/` as `v2_<what>.txt` (for example a copy of
   `sim_save.txt`). Never edit or delete the saves already there: `old_saves_still_load` loads them all, and
   fails if there is no save of the current version.
4. Run the tests.

A save with a version newer than the firmware (after going back to older firmware) is refused, because its
values may mean something the old firmware doesn't know. `app.cpp` keeps it as the backup and starts a new
game; after updating the firmware again, the `restore` console command (key **B** in the simulator) brings
it back. There is one backup slot: the next unreadable save replaces it. Raise `kOldestSaveVersion`
only if you remove the steps for the oldest versions, which would wipe devices still on them.

### Add a new feature
1. Create `src/game/features/<feature>.cpp` with `#include "game/game.hpp"` and `namespace pet { ... }`.
2. Add its data to `State` (or `DayLog`) in `state.hpp`, and to `save.cpp`.
3. Add a `// ---- My feature (features/<feature>.cpp)` group of functions to `game.hpp`.
4. If it needs to check something every second, add a private `tick_<feature>(Time now)` and call
   it from `Game::tick` in `game.cpp`.
5. Add its numbers to `balance.hpp` and its events to `events.hpp`.
6. Write tests.

## Tests

[tests/test_core.cpp](../../tests/test_core.cpp) is a list of small checks, each wrapped in `TEST(name) { ... }`:

```cpp
TEST(drinking_rewards_and_undo) {
  Game g = fresh();                      // a new game at 09:00 on a fixed day
  g.drink(at(0, 10));                    // day 0, 10:00
  CHECK_EQ(g.state.xp, balance::kRewardGlass.xp);
  CHECK(g.undo_drink(at(0, 10)));
  CHECK_EQ(g.state.xp, 0);
}
```

`at(day, hour, minute)` makes a time; `CHECK(...)` and `CHECK_EQ(a, b)` report a failure with
the line number. Run them with `ctest --test-dir build`, or `./build/core_tests` to see every
test's name.
