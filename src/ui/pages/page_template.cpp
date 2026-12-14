// PAGE TEMPLATE: copy this file to start a new page.
//
// This file is built along with the others, so it always compiles, but it is not in
// the page list, so it never appears on the device. To make your own page:
//
//   1. Copy this file to src/ui/pages/<your_page>.cpp (for example water_history.cpp).
//   2. Rename template_page at the bottom (for example water_history_page) and change .name.
//   3. In src/ui/page.hpp, add:      extern const Page water_history_page;
//   4. In src/ui/page_list.cpp, give it a place in kPageLayout (a column and a row).
//   5. Build. New files are found automatically, nothing else to change.
//
// Every page has the same shape:
//   - static widget variables: the labels and buttons you change later
//   - create(): builds the widgets once at start-up
//   - refresh(): copies numbers from the game into the widgets (every second and after every tap)
//   - the Page struct at the bottom that ties it together
// `static` means "only this file can see it", so two pages can use the same names.
//
// Documentation/Code/UI.md explains pages in more detail.
#include "ui/page.hpp"

namespace ui {

// ============================================================ Widgets
// Widgets that refresh() changes. Widgets that never change (titles, hints) don't need one.
static lv_obj_t* s_glasses;    // a big number
static lv_obj_t* s_message;    // a line of text under it
static lv_obj_t* s_bar;        // a progress bar

// ============================================================ Page state
// Anything the page remembers between taps that isn't part of the game.
static int s_taps = 0;

// ============================================================ Build (once)
static void create(lv_obj_t* tile) {
  // An optional ring round the edge (remove it if you don't want one).
  page_ring(tile, colors::water);

  // The page title at the top.
  page_title(tile, "Template");

  // A big number. label(parent, font, colour, text) makes text; lv_obj_align places it:
  // LV_ALIGN_CENTER, then how far right (x) and down (y) from the centre, in pixels.
  s_glasses = label(tile, &lv_font_montserrat_48, colors::text, "0");
  lv_obj_align(s_glasses, LV_ALIGN_CENTER, 0, -60);

  s_message = label(tile, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_message, LV_ALIGN_CENTER, 0, -10);

  s_bar = bar(tile, 240, 12, colors::water);
  lv_obj_align(s_bar, LV_ALIGN_CENTER, 0, 24);

  // A button. button(parent, text, colour, width, height). on_click says what a tap does;
  // the code between { } runs on every tap, then the screen refreshes by itself.
  lv_obj_t* drink = button(tile, "Drink", colors::water, 160, 52);
  lv_obj_align(drink, LV_ALIGN_CENTER, 0, 90);
  on_click(drink, [] {
    game().drink(now());   // call the game: it updates the state and gives rewards
    s_taps++;              // something only this page remembers
    toast("Cheers!");      // a pop-up message
  });
}

// ============================================================ Refresh (often)
// Read from the game, write to the widgets. Never change the game in here.
static void refresh() {
  const pet::DayLog& today = game().day(pet::day_of(now()));
  int goal = game().state.water_goal;

  set_text(s_glasses, "%d", today.glasses());  // printf-style: %d = a whole number
  set_text(s_message, "of %d glasses  -  %d taps here", goal, s_taps);
  lv_bar_set_value(s_bar, 100 * today.glasses() / goal, LV_ANIM_OFF);
  set_text_color(s_message, today.glasses() >= goal ? colors::vitamins : colors::dim);
}

// ============================================================ Optional: react to game events
// Delete this function (and .on_event below) if the page doesn't need it.
static void on_event(const pet::Event& event) {
  if (event.type == pet::EventType::LevelUp) s_taps = 0;
}

// ============================================================ The page
const Page template_page = {
    .name = "Template",
    .create = create,
    .refresh = refresh,
    .on_event = on_event,
};

}  // namespace ui
