// The UI machinery: builds every page and overlay at start-up, moves between them,
// and keeps them up to date. You rarely need to change this file: pages live in
// pages/, overlays in overlays/, and their places in page_list.cpp.
//
// The update cycle (every second, and after every tap):
//   1. take the game's new events -> pop-ups and sounds (notifications.cpp)
//                                 -> each page's on_event (e.g. the cat hops on Home)
//   2. refresh the page on screen and its neighbours, and any open overlay
//   3. while the screen is dimmed, nudge everything a few pixels (against AMOLED burn-in)
//
// When the screen wakes, the cat may present a daily ceremony (the morning card, the evening wrap-up or the
// Sunday report card): see present_ceremony(). The evening one also comes up by itself over Home at 21:00.
#include "ui/ui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "src/misc/cache/instance/lv_image_cache.h"
#include "ui/assets.hpp"
#include "ui/updates.hpp"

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
struct Tile {
  lv_obj_t* tile = nullptr;          // the tileview's tile
  lv_obj_t* content = nullptr;       // the page's widgets: the page builds into this
  lv_obj_t* background = nullptr;    // the page's background picture, or nullptr (hidden while dimmed)
  std::string background_name;       // what it shows when its page is near (see "Backgrounds near the page")
  lv_obj_t* picture = nullptr;       // shows the snapshot while the pages slide (see "Fast swiping")
  lv_draw_buf_t* snapshot = nullptr; // the page drawn once, or nullptr when the page is live
};
static lv_obj_t* s_tileview = nullptr;
static std::vector<Tile> s_tiles;     // one per kPageLayout entry, same order
static std::vector<lv_obj_t*> s_dots; // one per column
static lv_obj_t* s_dot_row = nullptr; // a full-screen box holding the dots (hidden while dimmed)

static bool page_exists_at(int column, int row) {
  for (const PagePlace& place : kPageLayout)
    if (place.column == column && place.row == row) return true;
  return false;
}

// Which ways you can swipe from a page: to the pages next to it. A page below the main row always leads back up
// to it, and a page above it back down.
static lv_dir_t swipe_directions(const PagePlace& place) {
  int directions = LV_DIR_NONE;
  if (place.row == 0) {
    if (page_exists_at(place.column - 1, 0)) directions |= LV_DIR_LEFT;
    if (page_exists_at(place.column + 1, 0)) directions |= LV_DIR_RIGHT;
  }
  if (place.row > 0 || page_exists_at(place.column, place.row - 1)) directions |= LV_DIR_TOP;
  if (place.row < 0 || page_exists_at(place.column, place.row + 1)) directions |= LV_DIR_BOTTOM;
  return (lv_dir_t)directions;
}

// The tileview counts rows from 0 at the top, so a row above the main row (-1) moves every row down by one.
static uint32_t tile_row(const PagePlace& place) {
  int top = 0;
  for (const PagePlace& other : kPageLayout) top = std::min(top, other.row);
  return (uint32_t)(place.row - top);
}

// The place of the page on screen.
static const PagePlace& current_place() {
  lv_obj_t* tile = lv_tileview_get_tile_active(s_tileview);
  for (size_t i = 0; i < s_tiles.size(); i++)
    if (s_tiles[i].tile == tile) return kPageLayout[i];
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

// ---- Fast swiping
// Drawing a whole page takes the board about 45 ms, too slow for a smooth swipe, and every frame of a swipe
// redraws the whole screen. So while the pages slide, each page on screen is drawn once into a picture (a
// snapshot) and the picture slides instead: copying a picture is the fastest thing LVGL draws. The page's own
// widgets are hidden meanwhile and come back when the pages stop. A snapshot takes 434 KB; if there isn't room,
// the page is simply drawn live.

// On screen means inside the tileview, which clips its pages: not inside the screen's square. While the screen is
// dimmed the burn-in shift moves the tileview a few pixels, and the pages beside and above or below the current one
// then reach into the square by those pixels, though nothing of them is drawn. Counted as on screen, each took a
// 434 KB snapshot of its own: three or four at once instead of two.
static bool on_screen(const Tile& tile) {
  lv_area_t area, view;
  lv_obj_get_coords(tile.tile, &area);
  lv_obj_get_coords(s_tileview, &view);
  return area.x2 >= view.x1 && area.x1 <= view.x2 && area.y2 >= view.y1 && area.y1 <= view.y2;
}

static void freeze(Tile& tile) {
  if (tile.snapshot) return;
  tile.snapshot = lv_snapshot_take(tile.content, LV_COLOR_FORMAT_RGB565);
  if (!tile.snapshot) return;
  lv_image_set_src(tile.picture, tile.snapshot);
  show(tile.picture, true);
  show(tile.content, false);
}

static void thaw(Tile& tile) {
  if (!tile.snapshot) return;
  show(tile.content, true);
  show(tile.picture, false);
  lv_image_set_src(tile.picture, nullptr);
  lv_image_cache_drop(tile.snapshot); // the next snapshot may get the same address
  lv_draw_buf_destroy(tile.snapshot);
  tile.snapshot = nullptr;
}

// While the pages slide: snapshot each page that has come on screen, and free the ones that have gone.
static void freeze_pages_on_screen(lv_event_t*) {
  for (Tile& tile : s_tiles)
    if (!on_screen(tile)) thaw(tile);
  for (Tile& tile : s_tiles)
    if (on_screen(tile)) freeze(tile);
}

// The pages stopped. A swipe can end in a short settling slide, so wait until nothing moves any more.
static void thaw_pages_when_still(void*) {
  if (lv_obj_is_scrolling(s_tileview)) return; // its own end event comes later
  for (Tile& tile : s_tiles) thaw(tile);
}

// ---- Backgrounds near the page
// A page background is 424 KB of PSRAM, and seven pages have one. Only the pages near the one showing hold theirs:
// its column and the columns either side, the pages a swipe can reach (and the ones a swipe slides past). The
// others let theirs go, and assets.cpp frees it; it is read from the card again (about 120 ms) when its page comes
// near, before it can be swiped to.
static bool near_column(int column, int a, int b) {
  return std::abs(column - a) <= 1 || std::abs(column - b) <= 1;
}

// Pages in columns near a or b hold their backgrounds; the rest let them go.
static void keep_backgrounds_near(int a, int b) {
  for (size_t i = 0; i < s_tiles.size(); i++) {
    Tile& tile = s_tiles[i];
    if (!tile.background) continue;
    if (near_column(kPageLayout[i].column, a, b))
      set_sprite(tile.background, tile.background_name);
    else
      clear_sprite(tile.background);
  }
}

static void create_pages(lv_obj_t* screen) {
  s_tileview = lv_tileview_create(screen);
  lv_obj_set_size(s_tileview, kScreen, kScreen);
  lv_obj_set_style_bg_color(s_tileview, colors::background, 0);
  lv_obj_set_scrollbar_mode(s_tileview, LV_SCROLLBAR_MODE_OFF);
  // LVGL gives the tileview the "scrolled" state while it slides. The theme styles that state (a brighter scrollbar,
  // which is off anyway), and any style change of state makes LVGL restyle the tileview and every object on every
  // page, then lay them all out again, at the start of each swipe and again at its end. Without the style a swipe
  // marks about 250 objects for layout on the board instead of about 1,900.
  lv_obj_remove_style(s_tileview, nullptr, (lv_style_selector_t)LV_PART_SCROLLBAR | LV_STATE_SCROLLED);
  lv_obj_add_event_cb( // the page changed
      s_tileview,
      [](lv_event_t*) {
        keep_backgrounds_near(current_place().column, current_place().column);
        update();
      },
      LV_EVENT_VALUE_CHANGED, nullptr);

  int columns = 0;
  for (const PagePlace& place : kPageLayout) {
    Tile tile;
    tile.tile =
        lv_tileview_add_tile(s_tileview, (uint8_t)place.column, (uint8_t)tile_row(place), swipe_directions(place));
    lv_obj_remove_flag(tile.tile, LV_OBJ_FLAG_SCROLLABLE);
    // A see-through box the size of the tile, so the page can be hidden in one go while swiping.
    tile.content = lv_obj_create(tile.tile);
    lv_obj_remove_style_all(tile.content);
    lv_obj_set_size(tile.content, kScreen, kScreen);
    lv_obj_remove_flag(tile.content, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(tile.content, LV_OBJ_FLAG_CLICKABLE); // touches go to the tile, as before
    if (place.page->background) {
      tile.background_name = place.page->background;
      // Pages far from Home start without theirs (keep_backgrounds_near() below), so it isn't loaded for nothing.
      bool near_home = near_column(place.column, home_column(), home_column());
      tile.background = background(tile.content, near_home ? tile.background_name : std::string());
    }
    place.page->create(tile.content);
    tile.picture = lv_image_create(tile.tile);
    lv_obj_remove_flag(tile.picture, LV_OBJ_FLAG_CLICKABLE);
    show(tile.picture, false);
    s_tiles.push_back(tile);
    columns = std::max(columns, place.column + 1);
  }
  const PagePlace& home = place_of(home_page);
  lv_tileview_set_tile_by_index(s_tileview, (uint32_t)home.column, tile_row(home), LV_ANIM_OFF);
  keep_backgrounds_near(home.column, home.column);
  // Only now, so moving to Home above doesn't take snapshots.
  lv_obj_add_event_cb(s_tileview, freeze_pages_on_screen, LV_EVENT_SCROLL_BEGIN, nullptr);
  lv_obj_add_event_cb(s_tileview, freeze_pages_on_screen, LV_EVENT_SCROLL, nullptr);
  lv_obj_add_event_cb(
      s_tileview, [](lv_event_t*) { lv_async_call(thaw_pages_when_still, nullptr); }, LV_EVENT_SCROLL_END, nullptr);

  // Page dots in the gap at the bottom of the ring, on the ring's middle line, as if they were part of it:
  // orange = doing, pink = home, grey = settings. Left to right, centred on the bottom of the screen.
  const int dot_size = 8;
  const float dot_pitch = 16.0f; // centre to centre, along the arc
  const float radius = kPageRingSize / 2.0f - kPageRingWidth / 2.0f;
  const float step = dot_pitch / radius; // radians between dots
  lv_obj_t* dots = s_dot_row = container(screen);
  for (int column = 0; column < columns; column++) {
    // Angles go clockwise from 3 o'clock, so pi/2 is the bottom and smaller angles are further right.
    float angle = 3.14159265f / 2.0f + ((columns - 1) / 2.0f - column) * step;
    lv_obj_t* dot = lv_obj_create(dots);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, dot_size, dot_size);
    lv_obj_set_style_radius(dot, dot_size / 2, 0);
    lv_obj_set_pos(dot, (int32_t)std::lround(kScreen / 2.0f + std::cos(angle) * radius - dot_size / 2.0f),
                   (int32_t)std::lround(kScreen / 2.0f + std::sin(angle) * radius - dot_size / 2.0f));
    lv_color_t color = column == home_column()                ? colors::pink
                       : column < place_of(alarm_page).column ? colors::activity
                                                              : colors::dim;
    lv_obj_set_style_bg_color(dot, color, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_30, 0);
    s_dots.push_back(dot);
  }
}

// Only the page on screen and its neighbours (seen while swiping) need fresh data.
// A page above or below row 0 is only seen from its own column.
static void refresh_pages() {
  const PagePlace& here = current_place();
  for (const PagePlace& place : kPageLayout) {
    bool next_to_us = std::abs(place.column - here.column) <= 1;
    bool row_visible = place.row == 0 || place.column == here.column;
    if (next_to_us && row_visible) place.page->refresh();
  }
  for (int column = 0; column < (int)s_dots.size(); column++)
    set_bg_opa(s_dots[column], column == here.column ? LV_OPA_COVER : LV_OPA_30);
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

// The overlays are opaque and cover the whole screen, but LVGL would still draw the pages under them: the cat's
// animation behind the evening card, both pages in every frame of a swipe. So the pages are hidden while one shows.
static void hide_pages_under_overlays() {
  bool covered = false;
  for (const OpenState& state : s_overlays) covered = covered || is_open(state);
  show(s_tileview, !covered);
}

void open_overlay(const Overlay& overlay) {
  for (const Overlay* other : kOverlays)
    if (!other->show_when) close_overlay(*other); // one at a time
  OpenState& state = state_of(overlay);
  state.opened_at = lv_tick_get();
  if (overlay.on_open) overlay.on_open();
  show(state.layer, true);
  lv_obj_move_foreground(state.layer);
  hide_pages_under_overlays();
}

void close_overlay(const Overlay& overlay) {
  OpenState& state = state_of(overlay);
  if (!is_open(state)) return;
  if (overlay.on_close) overlay.on_close();
  show(state.layer, false);
  hide_pages_under_overlays();
}

bool overlay_open() {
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
  hide_pages_under_overlays(); // the overlays that follow the game may have come or gone
}

// ============================================================ Moving around

void go_to(const Page& page) {
  for (const Overlay* overlay : kOverlays)
    if (!overlay->show_when) close_overlay(*overlay);
  const PagePlace& place = place_of(page);
  keep_backgrounds_near(current_place().column, place.column); // the pages it slides past keep theirs on the way
  lv_tileview_set_tile_by_index(s_tileview, (uint32_t)place.column, tile_row(place), LV_ANIM_ON);
  update();
}

// Close the overlays (not the ones that follow the game) and go to `page`, unless it is already showing.
static void go_back_to(const Page& page) {
  if (overlay_open()) {
    for (const Overlay* overlay : kOverlays)
      if (!overlay->show_when) close_overlay(*overlay);
  }
  if (current_place().page != &page) go_to(page);
}

void go_home() {
  go_back_to(home_page);
}

bool showing(const Page& page) {
  return current_place().page == &page;
}

void set_page_background(const Page& page, const std::string& name) {
  for (size_t i = 0; i < kPageLayout.size() && i < s_tiles.size(); i++)
    if (kPageLayout[i].page == &page && s_tiles[i].background) {
      s_tiles[i].background_name = name;
      int column = current_place().column;
      if (near_column(kPageLayout[i].column, column, column)) set_sprite(s_tiles[i].background, name);
    }
}

void go_resting() {
  bool session = s_game->state.pomodoro.phase != pet::PomodoroPhase::Off;
  go_back_to(session ? pomodoro_page : home_page);
}

std::vector<std::string> screen_names() {
  std::vector<std::string> names;
  for (const PagePlace& place : kPageLayout) names.push_back(place.page->name);
  for (const Overlay* overlay : kOverlays)
    if (!overlay->show_when) names.push_back(overlay->name);
  return names;
}

bool show_screen(const std::string& name) {
  for (const PagePlace& place : kPageLayout) {
    if (name != place.page->name) continue;
    go_to(*place.page);
    return true;
  }
  for (const Overlay* overlay : kOverlays) {
    if (overlay->show_when || name != overlay->name) continue;
    open_overlay(*overlay);
    update();
    return true;
  }
  return false;
}

// ============================================================ The quiet-hours moon
// During quiet hours (Game::quiet_hours: no reminders, no sound but the alarm) a small crescent moon sits at the
// top of the screen, on every page and above every overlay and pop-up, so you can tell why the device is silent.
// It lives on LVGL's system layer, which is drawn above everything else. The dark badge with a black outline
// keeps the gold moon readable over the page rings, background pictures and plain black alike.

static lv_obj_t* s_moon = nullptr; // the badge, holding the moon

static lv_obj_t* moon_disc(lv_obj_t* parent, int diameter, lv_color_t color) {
  lv_obj_t* disc = lv_obj_create(parent);
  lv_obj_remove_style_all(disc);
  lv_obj_set_size(disc, diameter, diameter);
  lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(disc, color, 0);
  lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
  lv_obj_remove_flag(disc, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return disc;
}

static void create_quiet_moon() {
  s_moon = moon_disc(lv_layer_sys(), 32, colors::panel);
  lv_obj_set_style_border_color(s_moon, colors::background, 0);
  lv_obj_set_style_border_width(s_moon, 2, 0);
  lv_obj_align(s_moon, LV_ALIGN_TOP_MID, 0, 4); // above the page titles (y 34 and lower)
  // A crescent: a gold disc with a badge-coloured disc over its top right.
  lv_obj_center(moon_disc(s_moon, 18, colors::gold));
  lv_obj_align(moon_disc(s_moon, 15, colors::panel), LV_ALIGN_CENTER, 5, -4);
  show(s_moon, false);
}

static void refresh_quiet_moon() {
  show(s_moon, s_game->quiet_hours(now()));
}

// ============================================================ The screen (AMOLED burn-in)
// While nobody uses the device, the pages lose their background pictures and the page dots, and the
// whole screen moves a few pixels each minute, round a small square. No pixel then shows the same thing
// all day, which is what wears an AMOLED panel unevenly.

static Screen s_screen = Screen::Awake;
static bool s_wake_request = false;
static bool s_woken_by_popup = false; // the wake just asked for is for a pop-up, not for someone picking it up
static int s_shift_step = -1;         // which step of kShiftSteps the screen is at; -1 = centred

// The order the screen visits the spots round the centre: a 3 x 3 grid, in a loop.
static const int kShiftSteps[][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};

bool screen_dimmed() {
  return s_screen != Screen::Awake;
}

bool take_wake_request() {
  bool wanted = s_wake_request;
  s_wake_request = false;
  return wanted;
}

// Ask app.cpp to light the screen up (see notifications.cpp).
void wake_screen() {
  s_wake_request = true;
  s_woken_by_popup = true;
}

static void shift_screen() {
  int step = -1;
  if (screen_dimmed()) {
    int minutes = (int)(now() / 60) / std::max(1, pet::balance::kPixelShiftEveryMin);
    step = minutes % (int)(sizeof(kShiftSteps) / sizeof(kShiftSteps[0]));
  }
  if (step == s_shift_step) return;
  s_shift_step = step;
  int x = step < 0 ? 0 : kShiftSteps[step][0] * pet::balance::kPixelShiftPx;
  int y = step < 0 ? 0 : kShiftSteps[step][1] * pet::balance::kPixelShiftPx;
  lv_obj_set_style_translate_x(s_tileview, x, 0);
  lv_obj_set_style_translate_y(s_tileview, y, 0);
  lv_obj_set_style_translate_x(s_moon, x, 0); // the moon stays up all night: move it too
  lv_obj_set_style_translate_y(s_moon, y, 0);
}

// ============================================================ Daily ceremonies
// The first time someone wakes the screen in a part of the day (a touch or picking it up, not a reminder
// lighting it up), the cat presents that part's ceremony; the game says which one belongs to the time
// (Game::ceremony). The morning card is shown once a day. The evening recap (the wrap-up, or the Sunday report
// card) comes back on every wake until it is dismissed with its own button, and at 21:00 it also comes up by
// itself if the screen is on and showing Home. This is only remembered until the device restarts: a restart may
// show today's card again, which does no harm.

static int s_presented_day[4] = {-1, -1, -1, -1}; // per pet::Ceremony: the game day it was last shown
static int s_recap_dismissed_day = -1;            // the game day whose evening recap was dismissed

static const Overlay* ceremony_overlay(pet::Ceremony ceremony) {
  if (ceremony == pet::Ceremony::Morning) return &morning_card_overlay;
  if (ceremony == pet::Ceremony::Evening) return &wrap_up_overlay;
  if (ceremony == pet::Ceremony::Report) return &report_card_overlay;
  return nullptr;
}

static void present_ceremony() {
  if (!s_game->state.guide.tutorial_done) return; // a new cat's tutorial goes first
  pet::Time t = now();
  pet::Ceremony ceremony = s_game->ceremony(t);
  if (ceremony == pet::Ceremony::None || overlay_open()) return; // don't cover what the user left open
  int today = pet::day_of(t);
  int& presented = s_presented_day[(int)ceremony];
  bool recap_waiting = s_game->recap_time(t) && s_recap_dismissed_day != today;
  if (presented == today && !recap_waiting) return;
  presented = today;
  open_overlay(*ceremony_overlay(ceremony));
}

// The evening recap comes up by itself as its time starts, if someone is looking at Home.
static void present_recap_on_home() {
  pet::Time t = now();
  if (screen_dimmed() || current_place().page != &home_page || !s_game->recap_time(t)) return;
  if (s_presented_day[(int)s_game->ceremony(t)] == pet::day_of(t)) return;
  present_ceremony();
}

// A new cat's tutorial, over Home, until it is finished or skipped. Left alone it closes as the device goes Home, and
// is back on the next wake, at the step it was on.
static void present_tutorial() {
  if (s_game->state.guide.tutorial_done || screen_dimmed() || overlay_open() || !showing(home_page)) return;
  if (!updates::new_releases().empty() || s_game->state.alarm.ringing) return;
  open_overlay(tutorial_overlay);
}

void show_evening_recap() {
  pet::Time t = now();
  if (s_game->recap_time(t)) open_overlay(*ceremony_overlay(s_game->ceremony(t)));
}

void dismiss_evening_recap() {
  s_recap_dismissed_day = pet::day_of(now());
  close_overlay(wrap_up_overlay);
  close_overlay(report_card_overlay);
}

// After an update: what is new, until it is dismissed. Not over something open, nor over a focus session's sign.
static bool present_whats_new() {
  if (updates::new_releases().empty() || overlay_open()) return false;
  if (s_game->state.pomodoro.phase != pet::PomodoroPhase::Off) return false;
  open_overlay(whats_new_overlay);
  return true;
}

void set_screen(Screen screen) {
  // app.cpp calls this on every loop, so a pop-up's wake request is only true for the wake it caused.
  bool by_popup = s_woken_by_popup;
  s_woken_by_popup = false;
  if (screen == s_screen) return;
  bool waking = screen == Screen::Awake;
  s_screen = screen;
  // A reminder waking the screen must not be covered by a card. What's new goes first: the ceremony waits a wake.
  if (waking && !by_popup && !present_whats_new()) present_ceremony();
  // A cat you are close to says hello when you pick it up (not when a reminder lights the screen).
  if (waking && !by_popup && !overlay_open() && current_place().page == &home_page &&
      s_game->bond_level() >= pet::balance::kBondGreetLevel)
    home_greet();
  bool dimmed = screen_dimmed();
  for (Tile& tile : s_tiles)
    if (tile.background) show(tile.background, !dimmed);
  show(s_dot_row, !dimmed);
  update(); // the pages switch face now, not at the next second
}

// ============================================================ The update cycle

// What one batch of events earned, as the action's pop-up says it: "+35 XP +13 coins +1 star" ("" = nothing).
static std::string rewards_text(const pet::Payout& earned) {
  std::string text;
  auto add = [&](int amount, const char* one, const char* many) {
    if (amount <= 0) return;
    if (!text.empty()) text += " ";
    text += format("+%d %s", amount, amount == 1 ? one : many);
  };
  add(earned.xp, "XP", "XP");
  add(earned.coins, "coin", "coins");
  add(earned.stars, "star", "stars");
  return text;
}

void update() {
  if (s_ready) {
    present_tutorial();
    toast_hold(is_open(state_of(tutorial_overlay))); // before the events below show their messages
  }
  // Everything earned since the last update is one action's (a tap runs update() straight after it).
  pet::Payout earned;
  toast_events_begin();
  for (const pet::Event& event : s_game->take_events()) {
    if (event.type == pet::EventType::Earned) earned += event.payout;
    show_notification(event);
    for (const PagePlace& place : kPageLayout)
      if (place.page->on_event) place.page->on_event(event);
  }
  toast_rewards(rewards_text(earned));
  if (!s_ready) return;
  present_recap_on_home();
  tick_hints();
  // An update downloaded over Wi-Fi is offered as soon as it is on the card, as one found at start-up is.
  updates::tick();
  if (updates::take_downloaded() && updates::good_time()) open_overlay(update_overlay);
  refresh_pages();
  refresh_overlays();
  update_alarm_sound();
  refresh_quiet_moon();
  shift_screen();
}

// ============================================================ Motion gestures

void on_motion(hal::Motion motion) {
  pet::Time t = now();
  switch (motion) {
  case hal::Motion::Shake:
    s_game->play(t);
    break;
  case hal::Motion::FaceDown: // only turns the screen off (app.cpp); expeditions come from exercise
  case hal::Motion::PickUp:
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

  updates::init(); // finish or undo the last update (which can put the old asset pack back), look for a new one
  assets::init();  // then open the pack, before any page asks for a sprite
  create_pages(screen);
  create_overlays();
  toast_init();
  celebration_init();  // above the pop-ups
  create_quiet_moon(); // above everything
  sound_init();
  s_ready = true;
  update();
  if (updates::offered() && updates::good_time())
    open_overlay(update_overlay);
  else if (present_whats_new())
    update();
}

} // namespace ui
