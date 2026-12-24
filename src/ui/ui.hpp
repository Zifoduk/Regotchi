// The user interface, as seen from app.cpp: start it, keep it updated, pass it
// motion gestures. Page and overlay files include ui/page.hpp instead.
//
// The screens are built with LVGL for the 466 x 466 round AMOLED. The pages sit in a
// row you swipe through (see page_list.cpp); overlays pop up on top of them.
#pragma once
#include <string>
#include <vector>

#include "game/game.hpp"
#include "hal/hal.hpp"
#include "ui/page.hpp"

namespace ui {

// ============================================================ Used by app.cpp
void init(pet::Game* game, hal::Platform* hw); // build every screen, once
// update() (declared in page.hpp) runs every second
void on_motion(hal::Motion motion); // shake, face down, pick up
// After a minute without a touch: Home, or the Focus page while a focus session runs, so its busy sign shows
void go_resting();

// What the panel is doing. app.cpp decides it (from touches, the time and the motion sensor) and sets the
// brightness; the UI changes what it draws to match.
enum class Screen {
  Awake,  // in use: everything shown
  Dimmed, // untouched for a while: the always-on face, nudged a few pixels every minute against burn-in
  Off,    // the panel is off (at night, or lying face down); drawn as Dimmed
};
void set_screen(Screen screen);
// True once after something on screen asked to light it up (a reminder pop-up). app.cpp wakes the screen.
bool take_wake_request();

// ============================================================ Behind the scenes
// Shared between the files in src/ui/. Pages don't need these.

// page_list.cpp: where each page sits, and which overlays exist.
struct PagePlace {
  const Page* page;
  int column; // 0 = leftmost; swipe left/right to change column
  int row;    // 0 = the main row; 1 = below the page in row 0 (swipe up to reach it);
              // -1 = above it (pull down to reach it)
};
extern const std::vector<PagePlace> kPageLayout;
extern const std::vector<const Overlay*> kOverlays;

// toast.cpp
void toast_init();
// Around showing the game's events: messages shown in between aren't an action's own, and at the end what the
// action earned ("+5 XP +3 coins", "" = nothing) is added to its message.
void toast_events_begin();
void toast_rewards(const std::string& rewards);
// While held, messages wait instead of showing (over the tutorial, whose headings they would cover).
void toast_hold(bool held);
// Show a page's hint, for longer than other messages. False (and nothing shown) while another message is up.
bool toast_hint(const std::string& text);
// hints.cpp: once a second, show the hint of the page on screen if it hasn't been seen yet
void tick_hints();
// celebration.cpp: the animation and sound for a big moment (see notifications.cpp for which event gets which)
enum class Celebration { None, Quest, LevelUp, PerfectDay, KnockOut, Milestone, Gift };
void celebration_init();
// picture: a sprite the celebration shows (Gift: what came out of the present; "" = a coin)
// waking: the screen is being woken for it, so it plays even though the screen is still dimmed
void celebrate(Celebration kind, const std::string& heading, const std::string& message, const char* sound_name,
               const std::string& picture = "", bool waking = false);
// sound.cpp
void sound_init();
void update_alarm_sound();
// notifications.cpp: the pop-up and sound for a game event
void show_notification(const pet::Event& event);
// ui.cpp: light the screen up for something the user should see (app.cpp does it, via take_wake_request)
void wake_screen();
// ui.cpp, for the smoke test: the name of every page and of every overlay a tap opens (pages first), and
// a way to show one of them by name. False if there is no such page or overlay.
std::vector<std::string> screen_names();
bool show_screen(const std::string& name);
void debug_show_room(bool on); // pages/home.cpp: the room's items shown or hidden, for timing (not saved)

} // namespace ui
