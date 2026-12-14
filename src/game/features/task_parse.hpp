// Voice tasks: turns a spoken task ("call mum tomorrow at five") into a title, a day and a time.
// Used by the New task overlay (ui/overlays/new_task.cpp). It has no state, so it is a plain
// function rather than part of Game. Tests for it are in tests/test_core.cpp.
#pragma once
#include <string>

namespace pet {

struct ParsedTask {
  std::string title;    // what's left once the day and time are removed, capitalised
  int day_offset = -1;  // -1 = no day said, 0 = today, 1 = tomorrow
  int minute = -1;      // minute of the day, -1 = no time said
};

// Understands: today, tonight, tomorrow; "at 5", "at five", "at 5:30", "at five thirty",
// "17:00", "5pm", "5 pm", "in the morning/afternoon/evening", "noon", "midnight".
// A bare hour from 1 to 6 is read as afternoon (people rarely mean 5 am).
ParsedTask parse_task(const std::string& text);

}  // namespace pet
