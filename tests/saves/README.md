# Frozen saves

Saves written by earlier firmware. The `old_saves_still_load` test in `tests/test_core.cpp` loads every
`.txt` file here, so a change to `src/game/save.cpp` that would lose a user's history fails the tests.

Version 2 started the game again (Documentation/Economy/Overhaul_plan.md, section 8): a version 1 save now loads
as a new founder's game that keeps only the device's settings. The test checks that for the `v1_...` files, and
the whole history for the others.

- **Never edit or delete these files.** A device in the field may still hold a save just like them.
- The name starts with the save's version: `v1_full.txt`, `v2_...txt`.
- When you raise `kSaveVersion`, add a save of the new version here (the test checks for one).
  Write it with the new firmware, for example from the simulator's `sim_save.txt`.

| File | What it is |
| :--- | :--- |
| `v1_full.txt` | 9 days of use: weigh-ins, water, vitamins, activities, tasks, the alarm, a target-date plan, a paused activity |
| `v1_early.txt` | The same, as the first version 1 firmware wrote it: no `reminders` or `plan` line, 3 volumes, shorter `day` lines |
| `v2_full.txt` | 9 days of use with the new economy (stars, the `earned` lines, the soft cap): weigh-ins, water, vitamins, activities, a task a day, the alarm, a target-date plan, a paused activity. Written by the game code at `b4a6355` + phase 2 |
