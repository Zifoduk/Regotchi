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
extern const Page cat_status_page;  // pages/cat_status.cpp
extern const Page pomodoro_page;    // pages/pomodoro.cpp (the Focus page)

extern const Overlay progress_overlay;       // overlays/progress.cpp
extern const Overlay trophies_overlay;       // overlays/trophies.cpp
extern const Overlay season_overlay;         // overlays/season.cpp
extern const Overlay new_task_overlay;       // overlays/new_task.cpp
extern const Overlay alarm_ringing_overlay;  // overlays/alarm_ringing.cpp
extern const Overlay wifi_overlay;           // overlays/wifi.cpp
extern const Overlay battery_overlay;        // overlays/battery.cpp
extern const Overlay update_overlay;         // overlays/update.cpp
extern const Overlay whats_new_overlay;      // overlays/whats_new.cpp
extern const Overlay tutorial_overlay;       // overlays/tutorial.cpp (ui.cpp opens it over Home for a new cat)
extern const Overlay guide_overlay;          // overlays/guide.cpp
extern const Overlay pomodoro_setup_overlay; // overlays/pomodoro_setup.cpp
extern const Overlay pomodoro_tasks_overlay; // overlays/pomodoro_tasks.cpp
// Opens by itself after a focus round, while no round runs (see pomodoro_check_in below).
extern const Overlay pomodoro_check_in_overlay; // overlays/pomodoro_check_in.cpp
// The daily ceremonies: ui.cpp opens one the first time the screen wakes in its part of the day. The evening
// recap (the wrap-up, or the report card on Sundays) comes back on every wake until it is dismissed.
extern const Overlay morning_card_overlay; // overlays/morning_card.cpp
extern const Overlay wrap_up_overlay;      // overlays/wrap_up.cpp
extern const Overlay report_card_overlay;  // overlays/report_card.cpp

// Change a page's background picture (ui.cpp). Home shows the room's wallpaper this way.
void set_page_background(const Page& page, const std::string& name);

// Extra things one page offers another.
void settings_scroll_to_plan(); // pages/settings.cpp: show the Weight plan settings
void shop_show_pantry();        // pages/shop.cpp: open the Shop on its Pantry tab
void home_greet();              // pages/home.cpp: the cat hops and sends a heart (a close cat greets you on wake)
// overlays/new_task.cpp: open New task so the task it saves also joins the focus session (then back to
// Session tasks)
void new_task_for_focus();
// overlays/pomodoro_check_in.cpp: focus round `round` just ended: ask which of the session's open tasks got done.
// Returns whether the check-in will show (false when it has nothing to ask or offer).
bool pomodoro_check_in(int round);

// ============================================================ The game and the device
pet::Game& game();   // the one game; call its actions, read game().state
hal::Platform& hw(); // the device: speech, motion sensor, beeps
pet::Time now();     // the current local time, to pass to the game

// ============================================================ Moving around
void go_to(const Page& page);
void go_home();
bool showing(const Page& page);            // `page` is the one on screen
void open_overlay(const Overlay& overlay); // closes any other overlay first
void close_overlay(const Overlay& overlay);
bool overlay_open(); // one opened with open_overlay is showing (not one that follows the game)
// The evening recap (ui.cpp). Its own button dismisses it: it then stops coming back until tomorrow evening.
void show_evening_recap();    // open tonight's recap again (Home's recap button); nothing outside recap time
void dismiss_evening_recap(); // close it for tonight

// ============================================================ Feedback
// A pop-up message at the top of the screen. Several queue up and show in turn.
void toast(const std::string& text);
// The same, with an Undo button that runs `undo` if tapped.
void toast_undo(const std::string& text, std::function<void()> undo);
// A message that is an action's own though a game event shows it (an activity saved): what it earned is added.
void toast_action(const std::string& text);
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
