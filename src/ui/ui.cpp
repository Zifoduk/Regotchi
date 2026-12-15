// The UI machinery: builds every page and overlay at start-up, moves between them,
// and keeps them up to date. You rarely need to change this file: pages live in
// pages/, overlays in overlays/, and their places in page_list.cpp.
//
// The update cycle (every second, and after every tap):
//   1. take the game's new events -> pop-ups and sounds (notifications.cpp)
//                                 -> each page's on_event (e.g. the cat hops on Home)
//   2. refresh the page on screen and its neighbours, and any open overlay
#include "ui/ui.hpp"

#include <algorithm>
#include <cstdlib>

namespace ui {

static pet::Game* s_game = nullptr;
static hal::Platform* s_hw = nullptr;
static bool s_ready = false; // every widget exists, so refreshing is safe

pet::Game& game() {
  return *s_game;
}
hal::Platform& hw() {
  return *s_hw;
}
pet::Time now() {
  return s_hw->local_time();
}

// ============================================================ Pages

// LVGL's "tileview" holds the pages as tiles in a grid and handles the swiping.
static lv_obj_t* s_tileview = nullptr;
static std::vector<lv_obj_t*> s_tiles; // one per kPageLayout entry, same order
static std::vector<lv_obj_t*> s_dots;  // one per column

static bool page_exists_at(int column, int row) {
  for (const PagePlace& place : kPageLayout)
    if (place.column == column && place.row == row) return true;
  return false;
}

// Which ways you can swipe from a page: to the pages next to it.
static lv_dir_t swipe_directions(const PagePlace& place) {
  int directions = LV_DIR_NONE;
  if (place.row == 0) {
    if (page_exists_at(place.column - 1, 0)) directions |= LV_DIR_LEFT;
    if (page_exists_at(place.column + 1, 0)) directions |= LV_DIR_RIGHT;
  } else {
    directions |= LV_DIR_TOP;
  }
  if (page_exists_at(place.column, place.row + 1)) directions |= LV_DIR_BOTTOM;
  return (lv_dir_t)directions;
}

// The place of the page on screen.
static const PagePlace& current_place() {
  lv_obj_t* tile = lv_tileview_get_tile_active(s_tileview);
  for (size_t i = 0; i < s_tiles.size(); i++)
    if (s_tiles[i] == tile) return kPageLayout[i];
  return kPageLayout[0];
}

static const PagePlace& place_of(const Page& page) {
  for (const PagePlace& place : kPageLayout)
    if (place.page == &page) return place;
  return kPageLayout[0];
}

static int home_column() {
  return place_of(home_page).column;
}

static void create_pages(lv_obj_t* screen) {
  s_tileview = lv_tileview_create(screen);
  lv_obj_set_size(s_tileview, kScreen, kScreen);
  lv_obj_set_style_bg_color(s_tileview, colors::background, 0);
  lv_obj_set_scrollbar_mode(s_tileview, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_event_cb(s_tileview, [](lv_event_t*) { update(); }, LV_EVENT_VALUE_CHANGED, nullptr); // page changed

  int columns = 0;
  for (const PagePlace& place : kPageLayout) {
    lv_obj_t* tile =
        lv_tileview_add_tile(s_tileview, (uint8_t)place.column, (uint8_t)place.row, swipe_directions(place));
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
    if (place.page->background) background(tile, place.page->background);
    place.page->create(tile);
    s_tiles.push_back(tile);
    columns = std::max(columns, place.column + 1);
  }
  const PagePlace& home = place_of(home_page);
  lv_tileview_set_tile_by_index(s_tileview, (uint32_t)home.column, (uint32_t)home.row, LV_ANIM_OFF);

  // Page dots in the gap at the bottom of the ring: orange = doing, pink = home, grey = settings.
  lv_obj_t* dots = lv_obj_create(screen);
  lv_obj_remove_style_all(dots);
  lv_obj_set_size(dots, LV_SIZE_CONTENT, 10);
  lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(dots, 8, 0);
  lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, -22);
  lv_obj_remove_flag(dots, LV_OBJ_FLAG_CLICKABLE);
  for (int column = 0; column < columns; column++) {
    lv_obj_t* dot = lv_obj_create(dots);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, 8, 8);
    lv_obj_set_style_radius(dot, 4, 0);
    lv_color_t color = column < home_column() ? colors::activity : column == home_column() ? colors::pink : colors::dim;
    lv_obj_set_style_bg_color(dot, color, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_30, 0);
    s_dots.push_back(dot);
  }
}

// Only the page on screen and its neighbours (seen while swiping) need fresh data.
// A page below row 0 is only seen from its own column.
static void refresh_pages() {
  const PagePlace& here = current_place();
  for (const PagePlace& place : kPageLayout) {
    bool next_to_us = std::abs(place.column - here.column) <= 1;
    bool row_visible = place.row == 0 || place.column == here.column;
    if (next_to_us && row_visible) place.page->refresh();
  }
  for (int column = 0; column < (int)s_dots.size(); column++)
    lv_obj_set_style_bg_opa(s_dots[column], column == here.column ? LV_OPA_COVER : LV_OPA_30, 0);
}

// ============================================================ Overlays

struct OpenState {
  lv_obj_t* layer = nullptr;
  uint32_t opened_at = 0;
};
static std::vector<OpenState> s_overlays; // one per kOverlays entry, same order

static OpenState& state_of(const Overlay& overlay) {
  for (size_t i = 0; i < kOverlays.size(); i++)
    if (kOverlays[i] == &overlay) return s_overlays[i];
  return s_overlays[0];
}

static bool is_open(const OpenState& state) {
  return !lv_obj_has_flag(state.layer, LV_OBJ_FLAG_HIDDEN);
}

static void create_overlays() {
  for (const Overlay* overlay : kOverlays) {
    // A black full-screen layer above the pages, hidden until opened.
    lv_obj_t* layer = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(layer);
    lv_obj_set_size(layer, kScreen, kScreen);
    lv_obj_set_style_bg_color(layer, colors::background, 0);
    lv_obj_set_style_bg_opa(layer, LV_OPA_COVER, 0);
    lv_obj_add_flag(layer, LV_OBJ_FLAG_CLICKABLE); // swallow touches meant for the page behind
    lv_obj_remove_flag(layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(layer, LV_OBJ_FLAG_HIDDEN);
    s_overlays.push_back({layer, 0});
    overlay->create(layer);
  }
}

void open_overlay(const Overlay& overlay) {
  for (const Overlay* other : kOverlays)
    if (!other->show_when) close_overlay(*other); // one at a time
  OpenState& state = state_of(overlay);
  state.opened_at = lv_tick_get();
  if (overlay.on_open) overlay.on_open();
  show(state.layer, true);
  lv_obj_move_foreground(state.layer);
}

void close_overlay(const Overlay& overlay) {
  OpenState& state = state_of(overlay);
  if (!is_open(state)) return;
  if (overlay.on_close) overlay.on_close();
  show(state.layer, false);
}

static bool any_overlay_open() {
  for (size_t i = 0; i < kOverlays.size(); i++)
    if (!kOverlays[i]->show_when && is_open(s_overlays[i])) return true;
  return false;
}

static void refresh_overlays() {
  for (size_t i = 0; i < kOverlays.size(); i++) {
    const Overlay& overlay = *kOverlays[i];
    OpenState& state = s_overlays[i];
    if (overlay.show_when) {
      // Follows the game: open while show_when() says so, above everything.
      bool wanted = overlay.show_when();
      show(state.layer, wanted);
      if (!wanted) continue;
      lv_obj_move_foreground(state.layer);
    } else {
      if (!is_open(state)) continue;
      if (overlay.auto_close_ms && lv_tick_elaps(state.opened_at) > overlay.auto_close_ms) {
        close_overlay(overlay);
        continue;
      }
    }
    overlay.refresh();
  }
}

// ============================================================ Moving around

void go_to(const Page& page) {
  for (const Overlay* overlay : kOverlays)
    if (!overlay->show_when) close_overlay(*overlay);
  const PagePlace& place = place_of(page);
  lv_tileview_set_tile_by_index(s_tileview, (uint32_t)place.column, (uint32_t)place.row, LV_ANIM_ON);
  update();
}

void go_home() {
  if (any_overlay_open()) {
    for (const Overlay* overlay : kOverlays)
      if (!overlay->show_when) close_overlay(*overlay);
  }
  if (current_place().page != &home_page) go_to(home_page);
}

// ============================================================ The update cycle

void update() {
  for (const pet::Event& event : s_game->take_events()) {
    show_notification(event);
    for (const PagePlace& place : kPageLayout)
      if (place.page->on_event) place.page->on_event(event);
  }
  if (!s_ready) return;
  refresh_pages();
  refresh_overlays();
  update_alarm_sound();
}

// ============================================================ Motion gestures

void on_motion(hal::Motion motion) {
  pet::Time t = now();
  switch (motion) {
  case hal::Motion::Shake:
    s_game->play(t);
    break;
  // case hal::Motion::DeskTap:
  //   s_game->drink(t);
  //   toast_undo("Tap! Glass of water logged", [] { game().undo_drink(now()); });
  //   break;
  case hal::Motion::FaceDown:
    s_game->focus_start(t);
    break;
  case hal::Motion::PickUp:
    s_game->focus_abort(t);
    break;
  }
  update();
}

// ============================================================ Start-up

void init(pet::Game* game, hal::Platform* hw) {
  s_game = game;
  s_hw = hw;

  lv_obj_t* screen = lv_screen_active();
  lv_obj_set_style_bg_color(screen, colors::background, 0);
  lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
  lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

  create_pages(screen);
  create_overlays();
  toast_init();
  sound_init();
  s_ready = true;
  update();
}

} // namespace ui
