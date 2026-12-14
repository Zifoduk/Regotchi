// LVGL user interface. Layout targets the 466x466 round AMOLED; anything
// outside the inscribed circle is invisible on the real panel.
#pragma once
#include "core/game.hpp"
#include "hal/hal.hpp"
#include "lvgl.h"

namespace ui {

constexpr int kScreen = 466;
constexpr int kSpriteScale = 2;  // 128 px art -> 256 px on screen, crisp integer scaling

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
// Behind sprites: lifts the black pixel outlines off the black AMOLED background.
inline lv_color_t backdrop() { return lv_color_hex(0x2A2330); }
}  // namespace col

// ---- shared state
pet::Game& game();
hal::Platform& hw();
pet::Time now();

// ---- lifecycle (ui.cpp)
void init(pet::Game* game, hal::Platform* hw);
void pump();                       // dispatch game events, then refresh widgets
void refresh();
void on_motion(hal::Motion m);
void go_home();
int current_page();

// ---- helpers (ui.cpp)
lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text = "");
void set_text(lv_obj_t* label, const char* fmt, ...);
lv_obj_t* sprite(lv_obj_t* parent, const char* name, int scale);
lv_obj_t* backdrop(lv_obj_t* parent, int diameter);  // soft disc to place sprites on
void set_sprite(lv_obj_t* img, const char* name);
lv_obj_t* button(lv_obj_t* parent, const char* text, lv_color_t color, int w, int h);
lv_obj_t* ring(lv_obj_t* parent, int size, int width, int start_deg, int end_deg, lv_color_t color);
// Full-screen progress ring that leaves the bottom gap free for the page dots.
lv_obj_t* page_ring(lv_obj_t* parent, lv_color_t color);
lv_obj_t* bar(lv_obj_t* parent, int w, int h, lv_color_t color);
lv_obj_t* page_title(lv_obj_t* tile, const char* text);
void toast(const char* text);
void sound(const char* name);      // named sound effects, see ui.cpp
void after_action();               // call after any game action from a widget

// ---- home screen (ui_home.cpp)
void home_create(lv_obj_t* tile);
void home_refresh();
void home_event(const pet::Event& e);

// ---- tracker pages (ui_pages.cpp)
void pages_create(lv_obj_t* tileview);  // adds tiles 1..N
void pages_refresh();
void alarm_overlay_create();
void alarm_overlay_refresh();

}  // namespace ui
