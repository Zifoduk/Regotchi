// Everything a page or overlay file needs: include this one header.
//
// A PAGE is one screen in the swipe row (Home, Tasks, Settings, ...).
// An OVERLAY is a full-screen pop-up that covers the pages (Progress, New task, ...).
//
// To make a new page, copy pages/page_template.cpp and follow the steps at its top.
// Documentation/Code/UI.md explains how it all fits together.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "game/game.hpp"
#include "hal/hal.hpp"
#include "lvgl.h"
#include "ui/widgets.hpp"

namespace ui {

// ============================================================ What a page file provides
struct Page {
  const char* name;
  // Build the page's widgets inside `tile` (a 466 x 466 area). Called once at start-up.
  void (*create)(lv_obj_t* tile);
  // Update the widgets from the game. Called every second and after every tap,
  // while the page is on screen or next to it.
  void (*refresh)();
  // Optional: react to game events (see game/events.hpp), whether on screen or not.
  void (*on_event)(const pet::Event& event) = nullptr;
  const char* background = nullptr;
};

// ============================================================ What an overlay file provides
struct Overlay {
  const char* name;
  // Build the overlay's widgets inside `layer` (a black 466 x 466 area). Called once at start-up.
  void (*create)(lv_obj_t* layer);
  // Update the widgets from the game. Called only while the overlay is open.
  void (*refresh)();
  // Optional: called each time it opens (to reset it) and closes (to clean up).
  void (*on_open)() = nullptr;
  void (*on_close)() = nullptr;
  // Optional: close by itself after this many milliseconds (0 = stay open).
  uint32_t auto_close_ms = 0;
  // Optional: open and close by itself, staying open while this returns true.
  // Such an overlay sits above everything and is not closed by going home.
  bool (*show_when)() = nullptr;
};

// ============================================================ All pages and overlays
// Each is defined at the bottom of its own file. Where the pages sit is in page_list.cpp.
extern const Page home_page;        // pages/home.cpp
extern const Page weigh_in_page;    // pages/weigh_in.cpp
extern const Page weight_plan_page; // pages/weight_plan.cpp
extern const Page activity_page;    // pages/activity.cpp
extern const Page tasks_page;       // pages/tasks.cpp
extern const Page alarm_page;       // pages/alarm.cpp
extern const Page settings_page;    // pages/settings.cpp
extern const Page shop_page;        // pages/shop.cpp

extern const Overlay progress_overlay;      // overlays/progress.cpp
extern const Overlay new_task_overlay;      // overlays/new_task.cpp
extern const Overlay alarm_ringing_overlay; // overlays/alarm_ringing.cpp
extern const Overlay wifi_overlay;          // overlays/wifi.cpp
// The daily ceremonies: ui.cpp opens one the first time the screen wakes in its part of the day. The evening
// recap (the wrap-up, or the report card on Sundays) comes back on every wake until it is dismissed.
extern const Overlay morning_card_overlay; // overlays/morning_card.cpp
extern const Overlay wrap_up_overlay;      // overlays/wrap_up.cpp
extern const Overlay report_card_overlay;  // overlays/report_card.cpp

// Extra things one page offers another.
void settings_scroll_to_plan(); // pages/settings.cpp: show the Weight plan settings

// ============================================================ The game and the device
pet::Game& game();   // the one game; call its actions, read game().state
hal::Platform& hw(); // the device: speech, motion sensor, beeps
pet::Time now();     // the current local time, to pass to the game

// ============================================================ Moving around
void go_to(const Page& page);
void go_home();
void open_overlay(const Overlay& overlay); // closes any other overlay first
void close_overlay(const Overlay& overlay);
// The evening recap (ui.cpp). Its own button dismisses it: it then stops coming back until tomorrow evening.
void show_evening_recap();    // open tonight's recap again (Home's recap button); nothing outside recap time
void dismiss_evening_recap(); // close it for tonight

// ============================================================ Feedback
// A pop-up message at the top of the screen. Several queue up and show in turn.
void toast(const std::string& text);
// The same, with an Undo button that runs `undo` if tapped.
void toast_undo(const std::string& text, std::function<void()> undo);
// A named sound effect: "tap", "drink", "reward", "fanfare"... (the list is in sound.cpp).
void sound(const char* name);
void preview_sound(pet::SoundGroup group); // a short sample at that group's volume

// ============================================================ The screen
// True while nobody is using the device (dimmed or off): pages show a calm, mostly dark face then,
// to save the AMOLED panel from burn-in. A touch wakes it up.
bool screen_dimmed();

// ============================================================ Refreshing
// Hand new game events out (pop-ups, sounds, on_event), then refresh what is on screen.
// It runs every second and after every tap for you; call it yourself only from a timer.
void update();

} // namespace ui
