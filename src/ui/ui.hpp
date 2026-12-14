// The user interface, as seen from app.cpp: start it, keep it updated, pass it
// motion gestures. Page and overlay files include ui/page.hpp instead.
//
// The screens are built with LVGL for the 466 x 466 round AMOLED. The pages sit in a
// row you swipe through (see page_list.cpp); overlays pop up on top of them.
#pragma once
#include <vector>

#include "game/game.hpp"
#include "hal/hal.hpp"
#include "ui/page.hpp"

namespace ui {

// ============================================================ Used by app.cpp
void init(pet::Game* game, hal::Platform* hw);  // build every screen, once
// update() (declared in page.hpp) runs every second
void on_motion(hal::Motion motion);  // shake, desk tap, face down, pick up
// go_home() (declared in page.hpp) runs after a minute without a touch

// ============================================================ Behind the scenes
// Shared between the files in src/ui/. Pages don't need these.

// page_list.cpp: where each page sits, and which overlays exist.
struct PagePlace {
  const Page* page;
  int column;  // 0 = leftmost; swipe left/right to change column
  int row;     // 0 = the main row; 1 = below the page in row 0 (swipe up to reach it)
};
extern const std::vector<PagePlace> kPageLayout;
extern const std::vector<const Overlay*> kOverlays;

// toast.cpp
void toast_init();
// sound.cpp
void sound_init();
void update_alarm_sound();
// notifications.cpp: the pop-up and sound for a game event
void show_notification(const pet::Event& event);

}  // namespace ui
