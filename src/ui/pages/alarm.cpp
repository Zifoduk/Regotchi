// Alarm: set the wake-up time, turn the alarm on or off, and pick the days it rings.
// When it rings, the Alarm ringing overlay (overlays/alarm_ringing.cpp) takes over.
#include "ui/page.hpp"

namespace ui {

struct RepeatChoice {
  uint8_t days; // bits: Monday = bit 0 ... Sunday = bit 6
  const char* name;
};
static const RepeatChoice kRepeatChoices[] = {
    {0x7F, "Every day"},
    {0x1F, "Weekdays"},
    {0x60, "Weekends"},
};
static const int kRepeatChoiceCount = sizeof(kRepeatChoices) / sizeof(kRepeatChoices[0]);

// ============================================================ Widgets
static lv_obj_t* s_time;
static lv_obj_t* s_switch;
static lv_obj_t* s_repeat;

// Move the alarm time by `minutes`, wrapping round midnight.
static void move_alarm(int minutes) {
  const pet::Alarm& alarm = game().state.alarm;
  game().set_alarm(alarm.enabled, (alarm.minute + minutes + 24 * 60) % (24 * 60));
}

// Switch to the next repeat choice.
static void next_repeat_choice() {
  uint8_t days = game().state.alarm.days_mask;
  int next = 0;
  for (int i = 0; i < kRepeatChoiceCount; i++)
    if (kRepeatChoices[i].days == days) next = (i + 1) % kRepeatChoiceCount;
  game().set_alarm_days(kRepeatChoices[next].days);
}

static void create(lv_obj_t* tile) {
  page_title(tile, "Alarm");
  lv_obj_t* disc = backdrop(tile, 84);
  lv_obj_align(disc, LV_ALIGN_TOP_MID, 0, 74);
  lv_obj_t* icon = sprite(tile, "icon_alarm", 2);
  lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 84);
  s_time = label(tile, &lv_font_montserrat_48, colors::text);
  lv_obj_align(s_time, LV_ALIGN_CENTER, 0, -40);

  const int steps[4] = {-60, 60, -5, 5};
  const char* names[4] = {"-1 h", "+1 h", "-5 m", "+5 m"};
  for (int i = 0; i < 4; i++) {
    lv_obj_t* b = button(tile, names[i], colors::accent, 76, 44);
    lv_obj_align(b, LV_ALIGN_CENTER, -126 + i * 84, 22);
    int minutes = steps[i];
    on_click_and_repeat(b, [minutes] { move_alarm(minutes); });
  }

  lv_obj_t* on_label = label(tile, &lv_font_montserrat_16, colors::text, "Alarm on");
  lv_obj_align(on_label, LV_ALIGN_CENTER, -40, 80);
  s_switch = make_switch(tile);
  lv_obj_align(s_switch, LV_ALIGN_CENTER, 50, 80);
  on_toggle(s_switch, [](bool on) { game().set_alarm(on, game().state.alarm.minute); });

  s_repeat = button(tile, "", colors::accent, 230, 44);
  lv_obj_align(s_repeat, LV_ALIGN_CENTER, 0, 136);
  on_click(s_repeat, next_repeat_choice);
}

static void refresh() {
  const pet::Alarm& alarm = game().state.alarm;
  set_text(s_time, "%s", clock_text(alarm.minute).c_str());
  set_switch(s_switch, alarm.enabled);
  const char* repeat = "Custom days";
  for (const RepeatChoice& choice : kRepeatChoices)
    if (choice.days == alarm.days_mask) repeat = choice.name;
  set_text(button_label(s_repeat), LV_SYMBOL_LOOP "  Repeat: %s", repeat);
}

const Page alarm_page = {
    .name = "Alarm",
    .create = create,
    .refresh = refresh,
    .background = "view_alarm",
};

} // namespace ui
