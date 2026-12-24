// Where every page sits, and the list of overlays.
//
// Adding a page: create its file (copy pages/page_template.cpp), add an `extern const Page`
// line for it in page.hpp, then give it a place here.
//
//                      column 0    1          2       3       4       5       6
//   row -1 (pull ↓):                        Cat
//   row 0 (swipe ←→):  Weigh-in  Activity   HOME    Tasks   Focus   Alarm   Settings
//   row 1 (swipe ↑):   Plan                 Shop
//
// Columns before Alarm are for doing things (orange page dots), Alarm and Settings
// are for settings (grey dots). The device starts on Home and returns to it after
// a minute without a touch. Columns must have no gaps; a page in row 1 is reached by
// swiping up from the row-0 page in its column, a page in row -1 by pulling down.
#include "ui/ui.hpp"

namespace ui {

const std::vector<PagePlace> kPageLayout = {
    // page              column  row
    {&weigh_in_page, 0, 0},    {&weight_plan_page, 0, 1}, {&activity_page, 1, 0}, {&home_page, 2, 0},
    {&cat_status_page, 2, -1}, {&shop_page, 2, 1},        {&tasks_page, 3, 0},    {&pomodoro_page, 4, 0},
    {&alarm_page, 5, 0},       {&settings_page, 6, 0},
};

// Overlays stack in this order: later ones are drawn above earlier ones.
const std::vector<const Overlay*> kOverlays = {
    &progress_overlay,      &trophies_overlay,       &season_overlay,         &morning_card_overlay,
    &wrap_up_overlay,       &report_card_overlay,    &new_task_overlay,       &wifi_overlay,
    &battery_overlay,       &pomodoro_setup_overlay, &pomodoro_tasks_overlay, &pomodoro_check_in_overlay,
    &guide_overlay,         &tutorial_overlay,       &whats_new_overlay,      &update_overlay,
    &alarm_ringing_overlay,
};

} // namespace ui
