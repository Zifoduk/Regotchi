// Focus setup (opened from the Focus page): how long the focus rounds and breaks are, how often the long break
// comes, and how many rounds a session has. A break set to Off is skipped: turn both off for no breaks at all.
// Changes during a session apply from the next round or break.
#include "ui/page.hpp"

namespace ui {

namespace balance = pet::balance;

// ============================================================ Widgets
static SettingRow s_focus, s_break, s_long_break, s_long_every, s_rounds;

static void create(lv_obj_t* layer) {
  page_title(layer, "Focus setup");

  lv_obj_t* list = lv_obj_create(layer);
  lv_obj_remove_style_all(list);
  lv_obj_set_size(list, 340, 284); // the five rows exactly; the hint under them scrolls into view
  lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 76);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(list, 6, 0);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);

  s_focus = stepper_row(list, "Focus", balance::kPomodoroFocusStep,
                        [](int step) { game().set_pomodoro_focus(game().state.pomodoro.focus_minutes + step); });
  s_break = stepper_row(list, "Break", balance::kPomodoroBreakStep,
                        [](int step) { game().set_pomodoro_break(game().state.pomodoro.break_minutes + step); });
  s_long_break = stepper_row(list, "Long break", balance::kPomodoroLongBreakStep, [](int step) {
    game().set_pomodoro_long_break(game().state.pomodoro.long_break_minutes + step);
  });
  s_long_every = stepper_row(list, "Long every", 1, [](int step) {
    game().set_pomodoro_long_break_every(game().state.pomodoro.long_break_every + step);
  });
  s_rounds =
      stepper_row(list, "Rounds", 1, [](int step) { game().set_pomodoro_rounds(game().state.pomodoro.rounds + step); });
  label(list, &lv_font_montserrat_14, colors::dim, "Breaks set to Off are skipped");

  lv_obj_t* done = button(layer, LV_SYMBOL_OK " Done", colors::vitamins, 140, 46);
  button_fill(done, colors::vitamins, colors::ink);
  lv_obj_align(done, LV_ALIGN_TOP_MID, 0, 366);
  on_click(done, [] { close_overlay(pomodoro_setup_overlay); });
}

// "5 min", or "Off" for 0
static std::string minutes_or_off(int minutes) {
  return minutes > 0 ? format("%d min", minutes) : std::string("Off");
}

static void refresh() {
  const pet::Pomodoro& p = game().state.pomodoro;
  set_text(s_focus.value, "%d min", p.focus_minutes);
  set_text(s_break.value, "%s", minutes_or_off(p.break_minutes).c_str());
  set_text(s_long_break.value, "%s", minutes_or_off(p.long_break_minutes).c_str());
  set_text(s_long_every.value, "%d rounds", p.long_break_every);
  set_text_color(s_long_every.value, p.long_break_minutes > 0 ? colors::pink : colors::dim);
  if (p.rounds > 0)
    set_text(s_rounds.value, "%d", p.rounds);
  else
    set_text(s_rounds.value, "No limit");
}

const Overlay pomodoro_setup_overlay = {
    .name = "Focus setup",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
