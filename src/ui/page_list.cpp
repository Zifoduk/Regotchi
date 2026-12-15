// Where every page sits, and the list of overlays.
//
// Adding a page: create its file (copy pages/page_template.cpp), add an `extern const Page`
// line for it in page.hpp, then give it a place here.
//
//                      column 0    1          2       3      4       5
//   row 0 (swipe ←→):  Weigh-in  Activity   Tasks   HOME   Alarm   Settings
//   row 1 (swipe ↑):   Plan                          Shop
//
// Columns left of Home are for doing things (orange page dots), columns right of
// Home for settings (grey dots). The device starts on Home and returns to it after
// a minute without a touch. Columns must have no gaps; a page in row 1 is reached by
// swiping up from the row-0 page in its column.
#include "ui/ui.hpp"

namespace ui {

const std::vector<PagePlace> kPageLayout = {
    // page              column  row
    {&weigh_in_page, 0, 0}, {&weight_plan_page, 0, 1}, {&activity_page, 1, 0}, {&tasks_page, 2, 0},
    {&home_page, 3, 0},     {&shop_page, 3, 1},        {&alarm_page, 4, 0},    {&settings_page, 5, 0},
};

// Overlays stack in this order: later ones are drawn above earlier ones.
const std::vector<const Overlay*> kOverlays = {
    &progress_overlay, &morning_card_overlay, &wrap_up_overlay,       &report_card_overlay,
    &new_task_overlay, &wifi_overlay,         &alarm_ringing_overlay,
};

} // namespace ui
