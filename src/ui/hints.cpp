// Hints: the first time you stay on a page, a pop-up says the one thing about it that is easy to miss.
// Each shows once (Game::hint_waiting). The Guide (overlays/guide.cpp) explains the pages in full.
#include "ui/ui.hpp"

namespace ui {

static const uint32_t kSettleMs = 900; // on the page this long: not just swiping past it

struct PageHint {
  const Page* page;
  pet::Hint hint;
  const char* text;
};
static const PageHint kHints[] = {
    {&home_page, pet::Hint::Home, "Tip: stroke the cat to cheer it up"},
    {&cat_status_page, pet::Hint::Cat, "Tip: the gold lines say how to help your cat"},
    {&shop_page, pet::Hint::Shop, "Tip: new things unlock as you level up"},
    {&weigh_in_page, pet::Hint::WeighIn, "Tip: hold - or + to change the weight quickly"},
    {&activity_page, pet::Hint::Activity, "Tip: the cat goes exploring while you move"},
    {&tasks_page, pet::Hint::Tasks, "Tip: tap a task to tick it off, tap it again to undo"},
    {&pomodoro_page, pet::Hint::Focus, "Tip: red means busy and green means break"},
    {&alarm_page, pet::Hint::Alarm, "Tip: when it rings, stroke the cat to stop it"},
    {&settings_page, pet::Hint::Settings, "Tip: the Guide explains how everything works"},
};

static const Page* s_page = nullptr; // the page showing at the last look, and since when
static uint32_t s_page_since = 0;

void tick_hints() {
  for (const PageHint& entry : kHints) {
    if (!showing(*entry.page)) continue;
    if (s_page != entry.page || overlay_open() || screen_dimmed()) { // count again once the page is in view
      s_page = entry.page;
      s_page_since = lv_tick_get();
      return;
    }
    if (!game().hint_waiting(entry.hint) || lv_tick_elaps(s_page_since) < kSettleMs) return;
    // Not over the alarm, nor over a focus session's sign.
    if (game().state.alarm.ringing || game().state.pomodoro.phase != pet::PomodoroPhase::Off) return;
    if (toast_hint(entry.text)) game().see_hint(entry.hint);
    return;
  }
  s_page = nullptr; // a page without a hint
}

} // namespace ui
