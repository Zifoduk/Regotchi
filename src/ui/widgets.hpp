// Building blocks for the screens: colours, ready-styled widgets, tap handlers and
// text helpers. They wrap LVGL (the graphics library, https://docs.lvgl.io) so the
// pages can stay short. You can still call any lv_... function directly as well.
#pragma once
#include <functional>
#include <string>

#include "game/economy.hpp"
#include "lvgl.h"

namespace pet {
class Game;
}

namespace ui {

// The round screen is 466 x 466 pixels. Anything outside the circle is invisible
// on the real device, so keep widgets well inside it.
constexpr int kScreen = 466;
constexpr int kBatteryLowPercent = 15; // at or below this (and not plugged in) the battery's charge shows red
constexpr int kSpriteScale = 2;        // icons drawn 2x; the cat at scale 2 is its ready-made 192 px picture
// The coloured ring round the edge of a page (page_ring, and Home's four arcs). The page dots sit on its middle line.
constexpr int kPageRingSize = kScreen - 16; // across, outer edge to outer edge
constexpr int kPageRingWidth = 12;

// ============================================================ Colours
// (the palette is described in Documentation/Art/8bit_Pet_Character.md)
namespace colors {
inline const lv_color_t background = lv_color_hex(0x000000);
inline const lv_color_t black = lv_color_hex(0x000000);
inline const lv_color_t text = lv_color_hex(0xFFFFFF);
inline const lv_color_t dim = lv_color_hex(0x8C8494);    // secondary text
inline const lv_color_t pink = lv_color_hex(0xFDDAE3);   // titles, hints
inline const lv_color_t accent = lv_color_hex(0xF38AAD); // buttons on settings-type pages
inline const lv_color_t water = lv_color_hex(0x3D86FF);
inline const lv_color_t vitamins = lv_color_hex(0x7BD88F); // also "done" and "good"
inline const lv_color_t activity = lv_color_hex(0xFFB36B);
inline const lv_color_t tasks = lv_color_hex(0xB79CFF);
inline const lv_color_t gold = lv_color_hex(0xFFD966);
inline const lv_color_t alert = lv_color_hex(0xE8505B); // warnings, destructive buttons
inline const lv_color_t panel = lv_color_hex(0x1C1A20); // button and row backgrounds
inline const lv_color_t ink = lv_color_hex(0x141018);   // dark text on light fills
// The Focus page's sign, read from across the room: busy while a focus round runs, available in a break.
inline const lv_color_t busy = lv_color_hex(0xB3202C);
inline const lv_color_t available = lv_color_hex(0x1F8A3E);
// Disc behind sprites: lifts their black outlines off the black screen.
inline const lv_color_t backdrop = lv_color_hex(0x2A2330);
} // namespace colors

// ============================================================ Widgets
// Each function creates a widget inside `parent` and returns it. Position it
// afterwards with lv_obj_align(widget, LV_ALIGN_..., x, y) or lv_obj_center(widget).

// Text. Fonts: &lv_font_montserrat_14, _16, _20, _28 or _48 (the number is the size).
lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text = "");
// A rounded button with a centred text. Fill colour panel, outline `color`.
lv_obj_t* button(lv_obj_t* parent, const char* text, lv_color_t color, int width, int height);
lv_obj_t* button_label(lv_obj_t* button); // the text inside a button(), to change it
void button_fill(lv_obj_t* button, lv_color_t fill, lv_color_t text_color);
// A picture from assets/sprites/ by file name without ".png", e.g. "icon_heart".
// scale 2 draws every pixel as 2x2. An empty name makes an image with no picture yet.
lv_obj_t* sprite(lv_obj_t* parent, const std::string& name, int scale);
void set_sprite(lv_obj_t* sprite, const std::string& name);
// The image shows nothing, and lets its picture go (it may be freed). set_sprite() shows one again.
void clear_sprite(lv_obj_t* sprite);
// What the cat wears (features/catalog.cpp): its fur colour, and its head, neck and face things drawn on a cat
// sprite (one made with cat_sprite()). Call it when the cat is refreshed; it only changes what changed.
void dress_cat(lv_obj_t* cat, const pet::Game& game);
// A full-screen picture background behind everything else on parent
lv_obj_t* background(lv_obj_t* parent, const std::string& name);
// A circle of colour behind a sprite.
lv_obj_t* backdrop(lv_obj_t* parent, int diameter);
// A progress arc. Angles in degrees, clockwise from 3 o'clock. Set it with lv_arc_set_value(ring, 0..100).
lv_obj_t* ring(lv_obj_t* parent, int size, int width, int start_deg, int end_deg, lv_color_t color);
// The big ring around the edge of a page (with a gap at the bottom for the page dots).
lv_obj_t* page_ring(lv_obj_t* parent, lv_color_t color);
// A horizontal progress bar. Set it with lv_bar_set_value(bar, 0..100, LV_ANIM_OFF).
lv_obj_t* bar(lv_obj_t* parent, int width, int height, lv_color_t color);
// The title at the top of a page.
lv_obj_t* page_title(lv_obj_t* parent, const char* text);
// An on/off switch. Change it with set_switch(); react to it with on_toggle().
lv_obj_t* make_switch(lv_obj_t* parent);
void set_switch(lv_obj_t* sw, bool on);
// An invisible full-screen box. Put widgets in it to show or hide them all together.
lv_obj_t* container(lv_obj_t* parent);

// Rows for a list of settings (Settings, Focus setup). Put them in a scrolling flex column.
struct SettingRow {
  lv_obj_t* row;
  lv_obj_t* value; // the value text, e.g. "8 glasses"
};
// A grey row with `name` on the left. Put a control on its right yourself.
lv_obj_t* plain_row(lv_obj_t* list, const char* name);
// A row with  [-] value [+]  on the right. Pressing - calls change(-step); + calls change(+step).
SettingRow stepper_row(lv_obj_t* list, const char* name, int step, std::function<void(int)> change);

void show(lv_obj_t* widget, bool visible);               // show or hide
void set_text(lv_obj_t* label, const char* format, ...); // printf-style: set_text(l, "%d glasses", n)
void set_text_color(lv_obj_t* label, lv_color_t color);
// Style changes for refresh code. Each skips the change (and so the redraw) when it is already so: LVGL
// redraws a widget on every lv_obj_set_style_... call, even one that changes nothing.
void set_bg_color(lv_obj_t* widget, lv_color_t color);
void set_bg_opa(lv_obj_t* widget, lv_opa_t opa);
void set_border_color(lv_obj_t* widget, lv_color_t color);
// Blink a widget on and off (about once a second) to say "this needs you". Safe to call on every refresh.
void set_flashing(lv_obj_t* widget, bool flashing);
// Chevrons (> > >) along a ring() that light up one after another, clockwise (the way it fills).
// `parent` must be a full-screen box with the ring centred in it. Hidden until set_chasing(..., true).
lv_obj_t* ring_chevrons(lv_obj_t* parent, lv_obj_t* ring);
// Show and run the chevrons, or stop and hide them. Safe to call on every refresh.
// speed: 1 = normal, 0.5 = half as fast. It takes effect when the chase starts.
void set_chasing(lv_obj_t* chevrons, bool chasing, float speed = 1.0f);

// ============================================================ Reacting to touches
// Give each widget a piece of code to run, usually a lambda: on_click(btn, [] { ... });
// To use a variable from outside inside the lambda, list it in the [ ]: [i] { ... }.
// After the code runs, the whole screen is refreshed for you (ui::update()).
using Action = std::function<void()>;

void on_click(lv_obj_t* widget, Action action);
// For - and + buttons: runs once per tap, then again and again while held down.
void on_click_and_repeat(lv_obj_t* widget, Action action);
// Hold to confirm: a long press runs the action; a quick tap only shows `hint`.
void on_hold(lv_obj_t* widget, const char* hint, Action action);
// A stroke: runs the action each time a finger moves `distance` pixels across the widget.
void on_stroke(lv_obj_t* widget, int distance, Action action);
// Dragging on a widget: runs the action as a finger touches down on it (`moved` false), then each time the finger
// moves (`moved` true). `x` and `y` are the finger's place, measured from the widget's centre.
void on_drag(lv_obj_t* widget, std::function<void(int x, int y, bool moved)> action);
// A switch was flipped. `on` is its new position.
void on_toggle(lv_obj_t* sw, std::function<void(bool on)> action);
// Any other LVGL event, e.g. LV_EVENT_PRESSED or LV_EVENT_RELEASED.
void on_lv_event(lv_obj_t* widget, lv_event_code_t event, Action action);

// ============================================================ Scroll hints
// For a list that scrolls up and down: a "v 2 more" chip on the right of its bottom edge while rows are hidden
// below, and a small "^" on the right of its top edge while it is scrolled down. Tap either to scroll. Make them after
// the list (so they sit on top of it), then call refresh_scroll_hints() whenever the list changes or moves (after it is
// placed).
struct ScrollHints {
  lv_obj_t* list = nullptr;
  lv_obj_t* more = nullptr;
  lv_obj_t* up = nullptr;
  int row_pitch = 0; // a row's height plus the gap to the next one, to count the rows hidden below
};
ScrollHints scroll_hints(lv_obj_t* list, lv_color_t color, int row_pitch);
void refresh_scroll_hints(const ScrollHints& hints);

// ============================================================ Text
std::string format(const char* format, ...);              // printf into a std::string
std::string clock_text(int minute);                       // 1025 -> "17:05" (wraps past midnight)
std::string date_text(int game_day);                      // "3 Mar"
std::string cat_sprite(const char* mood, int body_stage); // ("happy", 2) -> "cat_happy_s2"
std::string flame_sprite(int streak);                     // the streak flame for a streak: "" for none, then 3 sizes
std::string item_sprite(int item);                        // a catalogue entry's picture: 0 -> "item_rug_round"
std::string wallpaper_sprite(int item); // Home's background with a wallpaper or scene (-1: the room's own)
std::string needs_text(pet::Missing missing, bool short_form); // "Lv 12" / "Unlocks at level 12"; "" when met
std::string boss_sprite(int week, int hp, int max_hp);         // the weekly boss, more battered as its HP drops

} // namespace ui
