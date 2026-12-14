// LVGL user interface. Layout targets the 466x466 round AMOLED; anything
// outside the inscribed circle is invisible on the real panel.
//
// Page layout (swipe left/right; Weigh-in also has the Weight plan below it):
//   Weigh-in | Activity | Tasks | HOME | Alarm | Settings
//   (doing things)              (main)  (settings and options)
// Overlays on top: Progress sheet (from Home), New task (from Tasks), alarm ringing.
#pragma once
#include <functional>

#include "core/game.hpp"
#include "hal/hal.hpp"
#include "lvgl.h"

namespace ui {

constexpr int kScreen = 466;
constexpr int kSpriteScale = 2;  // 128 px art -> 256 px on screen, crisp integer scaling

enum Page { kPageWeighIn = 0, kPageActivity, kPageTasks, kPageHome, kPageAlarm, kPageSettings, kPageCount };

// ---- palette (see Documentation/Art/8bit_Pet_Character.md)
namespace col {
inline lv_color_t bg() { return lv_color_hex(0x000000); }
inline lv_color_t text() { return lv_color_hex(0xFFFFFF); }
inline lv_color_t dim() { return lv_color_hex(0x8C8494); }
inline lv_color_t pink() { return lv_color_hex(0xFDDAE3); }
inline lv_color_t accent() { return lv_color_hex(0xF38AAD); }
inline lv_color_t water() { return lv_color_hex(0x3D86FF); }
inline lv_color_t vitamins() { return lv_color_hex(0x7BD88F); }
inline lv_color_t activity() { return lv_color_hex(0xFFB36B); }
inline lv_color_t tasks() { return lv_color_hex(0xB79CFF); }
inline lv_color_t gold() { return lv_color_hex(0xFFD966); }
inline lv_color_t alert() { return lv_color_hex(0xE8505B); }
inline lv_color_t panel() { return lv_color_hex(0x1C1A20); }
inline lv_color_t ink() { return lv_color_hex(0x141018); }  // dark text on light fills
// Behind sprites: lifts the black pixel outlines off the black AMOLED background.
inline lv_color_t backdrop() { return lv_color_hex(0x2A2330); }
}  // namespace col

// ---- shared state
pet::Game& game();
hal::Platform& hw();
pet::Time now();

// ---- lifecycle and navigation (ui.cpp)
void init(pet::Game* game, hal::Platform* hw);
void pump();                       // dispatch game events, then refresh widgets
void refresh();
void on_motion(hal::Motion m);
void go_page(int page, int row = 0);
void go_home();
int current_page();
bool on_home();

// ---- helpers (ui.cpp)
lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text = "");
void set_text(lv_obj_t* label, const char* fmt, ...);
lv_obj_t* sprite(lv_obj_t* parent, const char* name, int scale);
lv_obj_t* backdrop(lv_obj_t* parent, int diameter);  // soft disc to place sprites on
void set_sprite(lv_obj_t* img, const char* name);
lv_obj_t* button(lv_obj_t* parent, const char* text, lv_color_t color, int w, int h);
void button_fill(lv_obj_t* b, lv_color_t fill, lv_color_t text_color);
lv_obj_t* ring(lv_obj_t* parent, int size, int width, int start_deg, int end_deg, lv_color_t color);
lv_obj_t* page_ring(lv_obj_t* parent, lv_color_t color);  // leaves the bottom gap for the page dots
lv_obj_t* bar(lv_obj_t* parent, int w, int h, lv_color_t color);
lv_obj_t* page_title(lv_obj_t* tile, const char* text);
lv_obj_t* overlay(const char* name);  // full-screen layer above the pages, hidden
void show(lv_obj_t* obj, bool visible);
void toast(const char* text);
void toast_undo(const char* text, std::function<void()> undo);  // toast with an Undo button
void sound(const char* name);      // named sound effects, see ui.cpp
void after_action();               // call after any game action from a widget
const char* clock_text(int minute);  // "17:05" (wraps past midnight)

// ---- home screen (ui_home.cpp)
void home_create(lv_obj_t* tile);
void home_refresh();
void home_event(const pet::Event& e);

// ---- swipe pages (ui_pages.cpp)
void pages_create(lv_obj_t* tileview);  // every tile except Home
void pages_refresh(int page, int row);
void alarm_overlay_create();
void alarm_overlay_refresh();

// ---- overlays (ui_overlays.cpp)
void overlays_create();
void overlays_refresh();
void progress_open();
void newtask_open();
bool overlay_open();
void overlays_close();

}  // namespace ui
