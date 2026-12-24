# Desk Tamagotchi: notes for Claude

Read these before changing code in this repository:

- [Coding rules and standards](Documentation/Code/Coding_standards.md): the rules. Follow them.
- [How the code works](Documentation/Code/README.md): where things live and how they connect.

## Always

- Follow `Documentation/Code/Coding_standards.md`. The rules marked **must** (architecture, saved data,
  the undo rule) are not optional.
- Format C++ with `.clang-format` (`clang-format -i <file>` on the files you touch). Keep lines at 120 columns.
- Build with no warnings and run the tests before you finish: `cmake --build build -j && ctest --test-dir build`.
- Check the commit checklist in section 8 of the coding rules before reporting a change as done.
- Do not change what is saved (`src/game/state.hpp`, `src/game/save.cpp`) without following section 5.
- Put every number that sets a reward, goal or limit in `src/game/balance.hpp`.

## Release notes

Every change a user of the device would notice gets a note in `CHANGELOG.md`, in the same commit as the change.
The device's What's new screen and GitHub's release page both show it.

- Add it to the top section if that version isn't tagged yet (`git fetch --tags`, then `git tag -l 'v*'`). If it is
  tagged, start a new section above it. Never edit the section of a tagged version.
- Number the section from the last tagged version: a **new feature** raises Minor and resets Patch (`v1.1.0` to
  `v1.2.0`); **fixes and other changes** raise Patch (`v1.1.0` to `v1.1.1`). Raise Major only when asked to.
- One release has one number, set by its biggest change: when a feature joins an untagged `v1.1.1` section, rename it
  `v1.2.0`. More features don't raise it again.
- Write for the person using the device, in the format at the top of `CHANGELOG.md`. Changes they can't notice (docs,
  tests, tools, refactoring) get no note.
- Adding a note is not releasing: tag a version only when asked to.
