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
