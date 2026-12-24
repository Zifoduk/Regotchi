// Home: the watch face and the main way to use the pet.
//
// From the top:
//   - a pull-tab at the very top, "v (heart) 68 v": the cat's health, with arrows saying "pull down here". Pulling
//     down (or tapping the tab) opens the Cat page: how the cat feels, why, and how to help. It flashes red while
//     the cat is sick. In quiet hours the tab opens a gap after its left arrow for the moon badge, "v (moon)
//     (heart) 68", and moves sideways to keep that gap under the moon (it drops its right arrow, to stay inside
//     the round screen)
//   - four progress rings round the edge: water, vitamins, activity, tasks
//   - the clock and date, with the battery's charge right of the date (only when the device has a battery), red
//     when nearly empty; under them a status line that opens the Progress overlay
//   - a chip above the cat with the next task or the running activity timer; with a task it has a tick on its
//     right end to complete the task from here
//   - the cat: stroke it to pet it, tap it to make it hop. From bond 7 it follows a finger held on the floor, and
//     from bond 10 it does a little dance when left alone on Home for a moment (see "Bond perks"). Its mood icon is
//     left of its head (tap it: the scale and dumbbell open their pages, any other icon the Cat page with what is
//     behind the mood), the streak flame (it grows with the overall streak) right of it; tap the flame to open Progress
//   - the cat's room: the items placed from the Shop (two on the wall either side of the cat, one on the floor,
//     a rug under the cat), and the wallpaper the background shows (or a whole other room: a scene)
//   - this week's boss in the bottom-right corner, more battered as its HP drops, with its HP above it; each
//     logged habit fires a "-5" at it. Tap it to open Progress
//   - a wrapped present over the cat's belly when the cat has found a mystery gift: tap it to open it
//   - under the cat, small water and vitamin buttons (one tap logs a glass or a dose) with three quest pips
//     between them that fill as today's quests are done; tap the pips to open Progress
//   - from 21:00 until the day ends, a small recap button left of the chip: tap it to see the evening wrap-up
//     (or Sunday's report card) again
//
//   - while the cat is on an expedition (you exercise, or a focus session runs) a card stands in for it; when the
//     cat comes home a gold-edged card in its place says what the trip did and earned: tap it to close it
//
// The cat shows its mood (happy, sad, sleepy...) and briefly "reacts" to things you do.
// A reminder left undone makes the cat sad in its own way (thirsty, heavy, unwell, restless), with a
// matching icon, and flashes its button or ring. A task left past its time turns the chip red.
//
// While nobody uses it (the screen is dimmed) Home becomes a calm always-on face against AMOLED burn-in:
// only the cat, its icon and a grey clock that drifts to a new spot every minute. The room, the boss and the
// present hide too. While you exercise the cat on it exercises too.
#include <algorithm>
#include <cstdlib>

#include "ui/page.hpp"

namespace ui {

// Where the clock and date drift to on the always-on face, one spot a minute (x, y offsets in px).
// How long the cat celebrates a finished task (happy, with a tick and a heart).
static const uint32_t kTaskDoneReactionMs = 4000;

static const int kPipSize = 10;

static const int kClockDrift[][2] = {{0, 0}, {-28, 6}, {24, 12}, {-14, 18}, {30, 4}, {-30, 14}, {12, 20}, {-6, 8}};

// Where each spot of the room is (x, y from the centre), in pet::RoomSpot order: wall left, wall right, floor, rug.
// The wall spots sit either side of the cat, below the mood icon and the streak flame; the floor spot is under the
// left one. The rug is wider than the cat, so its ends show.
static const int kSpotPlace[pet::kRoomSpots][2] = {{-124, 23}, {132, 38}, {-124, 89}, {8, 112}};
static const int kBossX = 132, kBossY = 115;    // the boss stands in the bottom-right corner of the room
static const int kBossBarY = kBossY - 36;       // its HP bar, just above it
static const int kGiftX = 0, kGiftY = 95;       // a present sits in front of the cat, over its belly
static const int kCatY = 13;                    // the cat's centre, a little below the screen's centre
static const int kButtonY = 172;                // the water and vitamin buttons, under the cat
static const int kButtonX = 58;                 // ... either side of the quest pips
static const int kChipY = 135;                  // the chip's top, between the status line and the cat
static const int kPullTabY = 4;                 // the pull-tab's top, above the clock (where the quiet-hours moon goes)
static const int kPullTabGap = 6;               // between the parts of the pull-tab ...
static const int kPullTabMoonGap = 40;          // ... and after its left arrow in quiet hours, round the moon
static const int kPullTabPad = 10;              // inside the tab's ends ...
static const int kPullTabQuietPad = 6;          // ... in quiet hours, when it is off-centre and nearer the edge
static const uint32_t kPullNudgeEveryMs = 4000; // the tab's arrows dip once this often, to invite a pull

// The battery symbol for each charge, fullest first: at least this percent shows this symbol.
static const int kBatteryLevels[] = {90, 65, 40, 15, 0};
static const char* const kBatterySymbols[] = {LV_SYMBOL_BATTERY_FULL, LV_SYMBOL_BATTERY_3, LV_SYMBOL_BATTERY_2,
                                              LV_SYMBOL_BATTERY_1, LV_SYMBOL_BATTERY_EMPTY};

// ============================================================ Widgets
static lv_obj_t* s_tile;
static lv_obj_t* s_full_face;          // everything hidden on the always-on face: rings, buttons, chip, status
static lv_obj_t* s_rings[4];           // water, vitamins, activity, tasks
static lv_obj_t* s_activity_chevrons;  // chase along the activity ring while a session runs
static const float kChaseSpeed = 0.5f; // the activity ring's chevrons: half the usual speed
static lv_obj_t* s_time;
static lv_obj_t* s_date_row; // the date and the battery, centred together under the clock
static lv_obj_t* s_date;
static lv_obj_t* s_battery;   // "<battery symbol> 80%" right of the date (the quiet-hours moon covers the top)
static lv_obj_t* s_chip_row;  // the chip's pill: its outline, holding the text and the tick
static lv_obj_t* s_chip;      // "Next: Call mum 17:00" or the activity timer
static lv_obj_t* s_chip_done; // the tick at the right end of a task chip: completes that task
static lv_obj_t* s_recap;     // left of the chip in the evening: opens the wrap-up again
static lv_obj_t* s_cat;
static lv_obj_t* s_icon;       // small icon next to the cat: Zz, thermometer, scale, glass...
static lv_obj_t* s_away_text;  // a card shown instead of the cat during a focus expedition
static lv_obj_t* s_away_clock; // the dimmed face's line under the exercising cat: the expedition's time left
static lv_obj_t* s_trip;       // the report of an expedition just over: tap it away
static lv_obj_t* s_trip_heading;
static lv_obj_t* s_trip_body;
static lv_obj_t* s_status;  // "Kitten - Lv 1 - 3 coins >"
static lv_obj_t* s_flame;   // the streak flame left of the cat
static lv_obj_t* s_streak;  // the streak's length, under the flame
static lv_obj_t* s_pips[3]; // today's quests: filled when done
static lv_obj_t* s_water_button;
static lv_obj_t* s_water_text;
static lv_obj_t* s_vitamin_button;
static lv_obj_t* s_vitamin_text;
static lv_obj_t* s_room;                        // the room's items, behind the cat (hidden on the always-on face)
static lv_obj_t* s_room_items[pet::kRoomSpots]; // one picture per spot
static lv_obj_t* s_boss;
static lv_obj_t* s_boss_bar;       // its HP, under it
static lv_obj_t* s_gift;           // a present waiting to be opened
static lv_obj_t* s_pull_tab;       // at the top: pull down (or tap) for the Cat page
static lv_obj_t* s_pull_moon_room; // an empty gap after the left arrow, under the moon in quiet hours
static lv_obj_t* s_pull_heart;
static lv_obj_t* s_pull_health;      // the cat's health, 0..100
static lv_obj_t* s_pull_right_arrow; // hidden in quiet hours, when the tab moves right of centre

// ============================================================ Page state
static const char* s_icon_name = nullptr;  // which icon is showing (the scale and dumbbell open their pages)
static bool s_pull_tab_quiet = false;      // the pull-tab has its gap open for the quiet-hours moon
static const Page* s_chip_opens = nullptr; // the page the chip opens
static int s_chip_task_id = 0;             // the task the chip shows (0 = none)

// A short "reaction" (a mood and icon) shown instead of the cat's resting mood.
static const char* s_reaction_mood = nullptr;
static const char* s_reaction_icon = nullptr;
static uint32_t s_reaction_until = 0;

static int s_clock_spot = 0;                                 // which kClockDrift spot the clock is at
static int s_room_shown[pet::kRoomSpots] = {-2, -2, -2, -2}; // the item each spot shows (-2 = not set yet)
static int s_background_shown = -1;            // the scene or wallpaper the background shows (-1 = the plain room)
static std::string s_boss_shown = "boss_blob"; // the boss picture showing

static bool s_hopping = false;
static int s_breath = 0; // 0 or kSpriteScale: the idle up-down "breathing"

// ============================================================ Animations

static void react(const char* mood, const char* icon, uint32_t ms) {
  s_reaction_mood = mood;
  s_reaction_icon = icon;
  s_reaction_until = lv_tick_get() + ms;
}

static void set_y_offset(void* widget, int32_t y) {
  lv_obj_set_style_translate_y((lv_obj_t*)widget, y, 0);
}

// The cat jumps up `height` pixels and falls back.
static void hop(int height) {
  s_hopping = true;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, s_cat);
  lv_anim_set_exec_cb(&a, set_y_offset);
  lv_anim_set_values(&a, 0, -height);
  lv_anim_set_duration(&a, 160);
  lv_anim_set_reverse_duration(&a, 200); // then back down
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_completed_cb(&a, [](lv_anim_t*) { s_hopping = false; });
  lv_anim_start(&a);
}

// Idle "breathing": the cat moves one art pixel up and down.
static void breathe(lv_timer_t*) {
  if (s_hopping || game().state.focus.active) return;
  s_breath = s_breath ? 0 : kSpriteScale;
  lv_obj_set_style_translate_y(s_cat, s_breath, 0);
}

// A heart that floats up from the cat and fades away.
static void float_up(void* heart, int32_t step) {
  lv_obj_set_style_translate_y((lv_obj_t*)heart, -step, 0);
  lv_obj_set_style_opa((lv_obj_t*)heart, (lv_opa_t)(255 - step * 255 / 90), 0);
}

static void spawn_heart() {
  lv_obj_t* heart = sprite(s_tile, "icon_heart", 1);
  lv_obj_align(heart, LV_ALIGN_CENTER, (std::rand() % 140) - 70, -20 - std::rand() % 40);
  lv_obj_remove_flag(heart, LV_OBJ_FLAG_CLICKABLE);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, heart);
  lv_anim_set_exec_cb(&a, float_up);
  lv_anim_set_values(&a, 0, 90);
  lv_anim_set_duration(&a, 1100);
  lv_anim_set_completed_cb(&a, [](lv_anim_t* done) { lv_obj_delete_async((lv_obj_t*)done->var); });
  lv_anim_start(&a);
}

void home_greet() {
  if (!lv_obj_is_visible(s_cat)) return; // away on an expedition, or behind a trip report
  hop(16);
  spawn_heart();
}

static void set_x_offset(void* widget, int32_t x) {
  lv_obj_set_style_translate_x((lv_obj_t*)widget, x, 0);
}

static void set_opacity(void* widget, int32_t opa) {
  lv_obj_set_style_opa((lv_obj_t*)widget, (lv_opa_t)opa, 0);
}

static void start_anim(lv_obj_t* widget, lv_anim_exec_xcb_t exec, int32_t from, int32_t to, uint32_t ms,
                       uint32_t delay_ms, bool delete_after) {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, widget);
  lv_anim_set_exec_cb(&a, exec);
  lv_anim_set_values(&a, from, to);
  lv_anim_set_duration(&a, ms);
  lv_anim_set_delay(&a, delay_ms);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
  if (delete_after) lv_anim_set_completed_cb(&a, [](lv_anim_t* done) { lv_obj_delete_async((lv_obj_t*)done->var); });
  lv_anim_start(&a);
}

// ============================================================ Bond perks
// Bond 3's greeting is home_greet() above. Bond 7 (balance::kBondFollowLevel): a finger held on Home's floor (not
// on the cat or a button) draws the cat that way, up to kFollowMaxPx; let go and it walks back a moment later. Bond
// 10 (balance::kBondDanceLevel): left alone on Home for kDanceIdleMs after the screen wakes, it does a little dance
// (a sway, two hops and a heart), once a wake. Neither needs art: they move the cat's picture.

static const int kFollowMaxPx = 60;     // the furthest the cat walks from its place
static const int kFollowStepPx = 10;    // where the finger is, to this: small moves don't restart the walk
static const int kFollowPxPerSec = 180; // walking speed
static const uint32_t kFollowBackMs = 1200;
static const uint32_t kDanceIdleMs = 8000; // untouched this long after waking (the screen dims at 20 s)
static int s_walk_to = 0;                  // where the cat is walking to, as an x offset from its place
static lv_timer_t* s_walk_back = nullptr;
static bool s_danced = false; // this wake

// The cat can do a bond perk now: the bond is there, and the cat is on screen and not busy.
static bool perk_ready(int bond_level) {
  return game().bond_level() >= bond_level && showing(home_page) && !overlay_open() && !screen_dimmed() &&
         lv_obj_is_visible(s_cat) && !game().state.focus.active;
}

static void sway(void* cat, int32_t step);

static void walk_to(int x) {
  if (x == s_walk_to) return;
  int from = (int)lv_obj_get_style_translate_x(s_cat, LV_PART_MAIN);
  s_walk_to = x;
  lv_anim_delete(s_cat, set_x_offset);
  lv_anim_delete(s_cat, sway); // a dance stops for the finger
  uint32_t ms = (uint32_t)std::max(80, std::abs(x - from) * 1000 / kFollowPxPerSec);
  start_anim(s_cat, set_x_offset, from, x, ms, 0, false);
}

static void follow_finger(lv_event_t* e) {
  lv_indev_t* touch = lv_indev_active();
  if (lv_event_get_code(e) != LV_EVENT_PRESSING) { // let go: back to its place in a moment
    if (s_walk_to == 0) return;
    if (s_walk_back) lv_timer_delete(s_walk_back);
    s_walk_back = lv_timer_create(
        [](lv_timer_t*) {
          s_walk_back = nullptr;
          walk_to(0);
        },
        kFollowBackMs, nullptr);
    lv_timer_set_repeat_count(s_walk_back, 1);
    return;
  }
  if (!touch || lv_indev_get_scroll_obj(touch) || !perk_ready(pet::balance::kBondFollowLevel)) return; // a swipe
  if (s_walk_back) {
    lv_timer_delete(s_walk_back);
    s_walk_back = nullptr;
  }
  lv_point_t at;
  lv_indev_get_point(touch, &at);
  int x = (at.x - kScreen / 2) / kFollowStepPx * kFollowStepPx;
  walk_to(std::clamp(x, -kFollowMaxPx, kFollowMaxPx));
}

static void sway(void* cat, int32_t step) { // 0 .. 600: three swings either side, ending in its place
  int32_t phase = step % 200;
  int32_t swing = phase < 100 ? phase : 200 - phase; // 0 .. 100 .. 0
  set_x_offset(cat, (step / 200) % 2 ? -swing / 8 : swing / 8);
}

static void dance() {
  lv_anim_delete(s_cat, set_x_offset);
  start_anim(s_cat, sway, 0, 600, 1200, 0, false);
  hop(12);
  lv_timer_t* second = lv_timer_create(
      [](lv_timer_t*) {
        hop(18);
        spawn_heart();
      },
      600, nullptr);
  lv_timer_set_repeat_count(second, 1);
}

// From refresh(), once a second.
static void refresh_bond_perks() {
  if (screen_dimmed()) { // back in its place, and a dance for the next wake
    s_danced = false;
    if (s_walk_to != 0) {
      lv_anim_delete(s_cat, set_x_offset);
      s_walk_to = 0;
      set_x_offset(s_cat, 0);
    }
    return;
  }
  if (s_danced || s_walk_to != 0 || s_hopping || lv_display_get_inactive_time(nullptr) < kDanceIdleMs) return;
  if (!perk_ready(pet::balance::kBondDanceLevel)) return;
  s_danced = true;
  dance();
}

// A logged habit hurts the boss: a red "-5" flies from the cat into it, and it flinches.
static void hit_boss(int damage) {
  if (screen_dimmed() || lv_obj_has_flag(s_boss, LV_OBJ_FLAG_HIDDEN)) return;
  lv_obj_t* number = label(s_full_face, &lv_font_montserrat_28, colors::alert);
  set_text(number, "-%d", damage);
  lv_obj_remove_flag(number, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(number, LV_ALIGN_CENTER, 0, kCatY - 40);
  const uint32_t flight_ms = 500;
  start_anim(number, set_x_offset, 0, kBossX, flight_ms, 0, false);
  start_anim(number, set_y_offset, 0, kBossY - kCatY, flight_ms, 0, false);
  start_anim(number, set_opacity, LV_OPA_COVER, LV_OPA_TRANSP, 250, flight_ms, true);
  // The boss flinches as it lands.
  lv_anim_t shake;
  lv_anim_init(&shake);
  lv_anim_set_var(&shake, s_boss);
  lv_anim_set_exec_cb(&shake, set_x_offset);
  lv_anim_set_values(&shake, -6, 6);
  lv_anim_set_duration(&shake, 60);
  lv_anim_set_reverse_duration(&shake, 60);
  lv_anim_set_repeat_count(&shake, 2);
  lv_anim_set_delay(&shake, flight_ms);
  lv_anim_set_completed_cb(&shake, [](lv_anim_t* done) { set_x_offset(done->var, 0); });
  lv_anim_start(&shake);
}

// The waiting present hops now and then, so it gets noticed.
static void start_gift_hop() {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, s_gift);
  lv_anim_set_exec_cb(&a, set_y_offset);
  lv_anim_set_values(&a, 0, -10);
  lv_anim_set_duration(&a, 180);
  lv_anim_set_reverse_duration(&a, 220);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_repeat_delay(&a, 2000);
  lv_anim_start(&a);
}

// ============================================================ Taps

static void drink() {
  game().drink(now());
  int glasses = game().day(pet::day_of(now())).glasses();
  const char* bonus = game().is_bonus_glass(glasses) ? "Bonus! " : "";
  toast_undo(format("%sGlass %d of %d", bonus, glasses, game().state.water_goal), [] { game().undo_drink(now()); });
}

static void take_vitamin() {
  int index = game().take_next_vitamin(now());
  if (index < 0) {
    toast("All vitamins taken today");
    return;
  }
  toast_undo(game().state.vitamins[index].name + " taken", [index] { game().undo_vitamin(index, now()); });
}

static void complete_chip_task() {
  int id = s_chip_task_id;
  for (const pet::Task& task : game().state.tasks) {
    if (task.id != id || task.done_day != -1) continue;
    game().complete_task(id, now());
    toast_undo("Done: " + task.title, [id] { game().undo_task(id, now()); });
    return;
  }
}

static void pet_the_cat() {
  game().pet(now());
  spawn_heart();
  sound("purr");
  react("happy", "icon_heart", 1500);
}

// ============================================================ Build

// A round 50 px button with an icon and a short text under it.
static lv_obj_t* round_button(lv_obj_t* parent, lv_color_t color, const char* icon, lv_obj_t** text_out) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_size(b, 50, 50);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(b, colors::panel, 0);
  lv_obj_set_style_border_color(b, color, 0);
  lv_obj_set_style_border_width(b, 2, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_bg_color(b, color, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(b, 0, 0); // icon and text only just fit
  lv_obj_t* img = sprite(b, icon, 1);
  lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
  *text_out = label(b, &lv_font_montserrat_14, colors::text, "");
  return b;
}

// One part of the chip's pill: a flat button filling its share of the pill (the pill draws the outline).
static lv_obj_t* chip_part(lv_obj_t* row, const char* text, int width) {
  lv_obj_t* part = button(row, text, colors::tasks, width, 26);
  lv_obj_set_style_border_width(part, 0, 0);
  lv_obj_set_style_radius(part, 0, 0); // the pill rounds the ends
  return part;
}

// The chip: a pill outlined in the task colour, with the text on the left and, for a task, a filled tick on the
// right. LVGL rounds all four corners of a widget alike, so the pill is a box that clips its corners, holding both.
static void create_chip(lv_obj_t* parent) {
  s_chip_row = lv_obj_create(parent);
  lv_obj_remove_style_all(s_chip_row);
  lv_obj_set_size(s_chip_row, LV_SIZE_CONTENT, 30);
  lv_obj_set_style_radius(s_chip_row, 15, 0);
  lv_obj_set_style_clip_corner(s_chip_row, true, 0);
  lv_obj_set_style_bg_color(s_chip_row, colors::panel, 0);
  lv_obj_set_style_bg_opa(s_chip_row, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(s_chip_row, colors::tasks, 0);
  lv_obj_set_style_border_width(s_chip_row, 2, 0);
  lv_obj_set_style_pad_all(s_chip_row, 0, 0); // the border alone keeps the parts inside the outline
  lv_obj_set_flex_flow(s_chip_row, LV_FLEX_FLOW_ROW);
  lv_obj_remove_flag(s_chip_row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(s_chip_row, LV_ALIGN_TOP_MID, 0, kChipY); // centred, with or without the tick

  s_chip = chip_part(s_chip_row, "", 216);
  lv_obj_set_style_bg_opa(s_chip, LV_OPA_TRANSP, 0);               // the pill's own fill shows through...
  lv_obj_set_style_bg_opa(s_chip, LV_OPA_COVER, LV_STATE_PRESSED); // ...until pressed: then it lights up
  lv_obj_t* chip_text = button_label(s_chip);
  lv_obj_set_style_text_font(chip_text, &lv_font_montserrat_14, 0);
  lv_label_set_long_mode(chip_text, LV_LABEL_LONG_MODE_DOTS); // "..." if too long
  lv_obj_set_width(chip_text, 196);
  on_click(s_chip, [] {
    if (s_chip_opens) go_to(*s_chip_opens);
  });

  s_chip_done = chip_part(s_chip_row, LV_SYMBOL_OK, 40);
  button_fill(s_chip_done, colors::tasks, colors::ink);
  on_click(s_chip_done, complete_chip_task);
}

// The expedition report: a card over the cat, gold-edged, that closes when tapped.
static void create_trip_card(lv_obj_t* tile) {
  s_trip = lv_obj_create(tile);
  lv_obj_remove_style_all(s_trip);
  lv_obj_set_size(s_trip, 300, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(s_trip, colors::panel, 0);
  lv_obj_set_style_bg_opa(s_trip, LV_OPA_90, 0);
  lv_obj_set_style_radius(s_trip, 20, 0);
  lv_obj_set_style_border_color(s_trip, colors::gold, 0);
  lv_obj_set_style_border_width(s_trip, 3, 0);
  lv_obj_set_style_pad_all(s_trip, 14, 0);
  lv_obj_set_style_pad_row(s_trip, 6, 0);
  lv_obj_set_flex_flow(s_trip, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_trip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_remove_flag(s_trip, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(s_trip, LV_ALIGN_CENTER, 0, 30); // below the chip
  s_trip_heading = label(s_trip, &lv_font_montserrat_20, colors::gold);
  s_trip_body = label(s_trip, &lv_font_montserrat_16, colors::text);
  lv_obj_set_style_text_align(s_trip_body, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(s_trip_body, LV_LABEL_LONG_MODE_WRAP); // a long line wraps instead of running off
  lv_obj_set_width(s_trip_body, 270);
  label(s_trip, &lv_font_montserrat_14, colors::dim, "Tap to close");
  on_click(s_trip, [] { game().dismiss_trip_report(); });
  show(s_trip, false);
}

// The pull-tab's arrows dip down and back now and then, to say "pull down".
static void nudge(lv_obj_t* arrow) {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, arrow);
  lv_anim_set_exec_cb(&a, set_y_offset);
  lv_anim_set_values(&a, 0, 4);
  lv_anim_set_duration(&a, 250);
  lv_anim_set_reverse_duration(&a, 250);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_repeat_delay(&a, kPullNudgeEveryMs);
  lv_anim_start(&a);
}

// The pull-tab at the top of the screen: "v (heart) 68 v". The tile behind it takes the pull; a tap works too.
static void create_pull_tab(lv_obj_t* parent) {
  s_pull_tab = lv_obj_create(parent);
  lv_obj_remove_style_all(s_pull_tab);
  lv_obj_set_size(s_pull_tab, LV_SIZE_CONTENT, 30);
  lv_obj_set_style_radius(s_pull_tab, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(s_pull_tab, colors::panel, 0);
  lv_obj_set_style_bg_opa(s_pull_tab, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(s_pull_tab, 2, 0);
  lv_obj_set_style_border_color(s_pull_tab, colors::pink, 0);
  lv_obj_set_style_pad_hor(s_pull_tab, kPullTabPad, 0);
  lv_obj_set_flex_flow(s_pull_tab, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(s_pull_tab, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(s_pull_tab, kPullTabGap, 0);
  lv_obj_align(s_pull_tab, LV_ALIGN_TOP_MID, 0, kPullTabY);
  lv_obj_add_flag(s_pull_tab, LV_OBJ_FLAG_CLICKABLE);
  on_click(s_pull_tab, [] { go_to(cat_status_page); });

  lv_obj_t* left_arrow = label(s_pull_tab, &lv_font_montserrat_14, colors::pink, LV_SYMBOL_DOWN);
  s_pull_moon_room = lv_obj_create(s_pull_tab);
  lv_obj_remove_style_all(s_pull_moon_room);
  lv_obj_set_size(s_pull_moon_room, kPullTabMoonGap - 2 * kPullTabGap, 1); // the gaps either side make up the rest
  lv_obj_remove_flag(s_pull_moon_room, LV_OBJ_FLAG_CLICKABLE);
  show(s_pull_moon_room, false);
  s_pull_heart = sprite(s_pull_tab, "icon_heart", 1);
  lv_obj_remove_flag(s_pull_heart, LV_OBJ_FLAG_CLICKABLE);
  s_pull_health = label(s_pull_tab, &lv_font_montserrat_16, colors::text);
  s_pull_right_arrow = label(s_pull_tab, &lv_font_montserrat_14, colors::pink, LV_SYMBOL_DOWN);
  nudge(left_arrow);
  nudge(s_pull_right_arrow);
}

static void create(lv_obj_t* tile) {
  s_tile = tile;
  s_full_face = container(tile);

  // The room, behind everything else (made first). Each spot gets its picture in refresh().
  s_room = container(tile);
  for (int spot = 0; spot < pet::kRoomSpots; spot++) {
    s_room_items[spot] = sprite(s_room, item_sprite(0), kSpriteScale);
    lv_obj_align(s_room_items[spot], LV_ALIGN_CENTER, kSpotPlace[spot][0], kSpotPlace[spot][1]);
    show(s_room_items[spot], false);
  }
  // The rug is the room's bottom layer: everything else in the room stands on it.
  lv_obj_move_background(s_room_items[(int)pet::RoomSpot::Rug]);

  // Four arcs round the edge, with a gap at the bottom for the page dots.
  const int starts[4] = {115, 195, 275, 355};
  const lv_color_t ring_colors[4] = {colors::water, colors::vitamins, colors::activity, colors::tasks};
  for (int i = 0; i < 4; i++)
    s_rings[i] = ring(s_full_face, kPageRingSize, kPageRingWidth, starts[i], starts[i] + 70, ring_colors[i]);
  s_activity_chevrons = ring_chevrons(s_full_face, s_rings[2]);

  s_time = label(tile, &lv_font_montserrat_48, colors::text, "--:--");
  lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, 32);
  s_date_row = container(tile);
  lv_obj_set_size(s_date_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(s_date_row, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(s_date_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(s_date_row, 12, 0);
  lv_obj_align(s_date_row, LV_ALIGN_TOP_MID, 0, 82);
  s_date = label(s_date_row, &lv_font_montserrat_16, colors::dim, "");
  s_battery = label(s_date_row, &lv_font_montserrat_14, colors::dim, ""); // a hidden one leaves the date centred
  show(s_battery, false);

  // lv_obj_t* disc = backdrop(tile, 260);
  // lv_obj_align(disc, LV_ALIGN_CENTER, 0, 47);
  s_cat = sprite(tile, "cat_idle_s0", kSpriteScale);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, kCatY);
  lv_obj_add_flag(s_cat, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(s_cat, LV_OBJ_FLAG_SCROLL_CHAIN); // a stroke pets the cat instead of changing page
  on_stroke(s_cat, 140, pet_the_cat);
  on_lv_event(s_cat, LV_EVENT_SHORT_CLICKED, [] {
    hop(16);
    sound("tap");
  });
  // Bond 7: the floor is the tile itself (the page's box lets touches through to it).
  lv_obj_t* floor = lv_obj_get_parent(tile);
  for (lv_event_code_t code : {LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST})
    lv_obj_add_event_cb(floor, follow_finger, code, nullptr);

  // The chip sits over the empty space above the cat's head.
  create_chip(s_full_face);
  s_recap = button(s_full_face, LV_SYMBOL_LIST, colors::pink, 40, 30);
  lv_obj_align(s_recap, LV_ALIGN_TOP_MID, -154, kChipY); // just left of the chip
  on_click(s_recap, show_evening_recap);
  show(s_recap, false);

  s_icon = sprite(tile, "icon_zz", kSpriteScale);
  lv_obj_align(s_icon, LV_ALIGN_CENTER, 50, kCatY - 52);
  show(s_icon, false);
  on_click(s_icon, [] {
    if (!s_icon_name) return;
    std::string icon = s_icon_name;
    if (icon == "icon_scale")
      go_to(weigh_in_page);
    else if (icon == "icon_dumbbell")
      go_to(activity_page);
    else
      go_to(cat_status_page); // why the cat feels this way, and what would help
  });

  // Today's quests as three pips between the water and vitamin buttons.
  lv_obj_t* pips = lv_obj_create(s_full_face);
  lv_obj_remove_style_all(pips);
  lv_obj_set_size(pips, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(pips, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(pips, 8, 0);
  lv_obj_set_style_pad_all(pips, 4, 0); // a little more to tap
  lv_obj_align(pips, LV_ALIGN_CENTER, 0, kButtonY + 25);
  for (lv_obj_t*& pip : s_pips) {
    pip = lv_obj_create(pips);
    lv_obj_remove_style_all(pip);
    lv_obj_set_size(pip, kPipSize, kPipSize);
    lv_obj_set_style_radius(pip, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(pip, 2, 0);
    lv_obj_set_style_border_color(pip, colors::gold, 0);
    lv_obj_set_style_bg_color(pip, colors::gold, 0);
    lv_obj_remove_flag(pip, LV_OBJ_FLAG_CLICKABLE);
  }
  on_click(pips, [] { open_overlay(progress_overlay); });

  // The streak flame, right of the cat (the mood icon is on the left).
  s_flame = sprite(s_full_face, "icon_flame_1", kSpriteScale);
  lv_obj_align(s_flame, LV_ALIGN_CENTER, 0, kButtonY - 15);
  s_streak = label(s_full_face, &lv_font_montserrat_16, colors::black);
  lv_obj_align(s_streak, LV_ALIGN_CENTER, 0, kButtonY);
  for (lv_obj_t* part : {s_flame, s_streak}) {
    lv_obj_add_flag(part, LV_OBJ_FLAG_CLICKABLE);
    on_click(part, [] { open_overlay(progress_overlay); });
  }

  s_water_button = round_button(s_full_face, colors::water, "icon_glass", &s_water_text);
  lv_obj_align(s_water_button, LV_ALIGN_CENTER, -kButtonX, kButtonY);
  on_click(s_water_button, drink);
  s_vitamin_button = round_button(s_full_face, colors::vitamins, "icon_pill", &s_vitamin_text);
  lv_obj_align(s_vitamin_button, LV_ALIGN_CENTER, kButtonX, kButtonY);
  on_click(s_vitamin_button, take_vitamin);

  // On a card of its own, so it reads over the room's picture.
  s_away_text = label(tile, &lv_font_montserrat_20, colors::text, "");
  lv_obj_set_style_text_align(s_away_text, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_bg_color(s_away_text, colors::panel, 0);
  lv_obj_set_style_bg_opa(s_away_text, LV_OPA_90, 0);
  lv_obj_set_style_radius(s_away_text, 20, 0);
  lv_obj_set_style_border_color(s_away_text, colors::activity, 0);
  lv_obj_set_style_border_width(s_away_text, 2, 0);
  lv_obj_set_style_pad_hor(s_away_text, 20, 0);
  lv_obj_set_style_pad_ver(s_away_text, 14, 0);
  lv_obj_align(s_away_text, LV_ALIGN_CENTER, 0, 8);
  show(s_away_text, false);
  create_trip_card(tile);
  s_away_clock = label(tile, &lv_font_montserrat_16, colors::dim, "");
  lv_obj_align(s_away_clock, LV_ALIGN_CENTER, 0, kCatY + 112);
  show(s_away_clock, false);

  // This week's boss in the corner, with its HP above it. Tap it to see the fight in Progress.
  s_boss = sprite(s_full_face, "boss_blob", kSpriteScale);
  lv_obj_align(s_boss, LV_ALIGN_CENTER, kBossX, kBossY);
  lv_obj_add_flag(s_boss, LV_OBJ_FLAG_CLICKABLE);
  on_click(s_boss, [] { open_overlay(progress_overlay); });
  s_boss_bar = bar(s_full_face, 52, 10, colors::alert);
  lv_obj_set_style_bg_color(s_boss_bar, colors::ink, LV_PART_MAIN); // a dark track, so it reads over the room
  lv_obj_set_style_bg_opa(s_boss_bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_border_color(s_boss_bar, colors::ink, LV_PART_MAIN);
  lv_obj_set_style_border_width(s_boss_bar, 2, LV_PART_MAIN);
  lv_obj_set_style_pad_all(s_boss_bar, 2, LV_PART_MAIN); // the red HP sits inside the border
  lv_obj_align(s_boss_bar, LV_ALIGN_CENTER, kBossX, kBossBarY);

  s_gift = sprite(s_full_face, "icon_gift", kSpriteScale);
  lv_obj_align(s_gift, LV_ALIGN_CENTER, kGiftX, kGiftY);
  lv_obj_add_flag(s_gift, LV_OBJ_FLAG_CLICKABLE);
  on_click(s_gift, [] { game().open_gift(now()); });
  show(s_gift, false);
  start_gift_hop();

  s_status = button(s_full_face, "", colors::background, 250, 30);
  lv_obj_set_style_border_width(s_status, 0, 0);
  lv_obj_set_style_bg_opa(s_status, LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_font(button_label(s_status), &lv_font_montserrat_14, 0);
  set_text_color(button_label(s_status), colors::pink);
  lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 100); // under the date
  on_click(s_status, [] { open_overlay(progress_overlay); });

  create_pull_tab(s_full_face);
  lv_obj_move_foreground(s_full_face); // the chip and buttons sit above the cat's (mostly empty) picture
  lv_timer_create(breathe, 700, nullptr);
}

// ============================================================ Refresh

static const char* mood_name(pet::Mood mood) {
  switch (mood) {
  case pet::Mood::Happy:
    return "happy";
  case pet::Mood::Active:
    return "active";
  case pet::Mood::Sleep:
    return "sleep";
  case pet::Mood::Sad:
    return "sad";
  case pet::Mood::Sick:
    return "sick";
  case pet::Mood::Thirsty:
    return "thirsty";
  case pet::Mood::Heavy:
    return "heavy";
  case pet::Mood::Unwell:
    return "unwell";
  case pet::Mood::Restless:
    return "restless";
  case pet::Mood::Hungry:
    return "hungry";
  default:
    return "idle";
  }
}

// The icon next to the cat when nothing special is happening.
static const char* resting_icon(pet::Mood mood) {
  if (game().state.alarm.ringing) return "icon_alarm";
  if (mood == pet::Mood::Sleep) return "icon_zz";
  if (mood == pet::Mood::Sick) return "icon_thermo";
  if (mood == pet::Mood::Thirsty) return "icon_glass";
  if (mood == pet::Mood::Unwell) return "icon_pill";
  if (mood == pet::Mood::Heavy) return "icon_scale";
  if (mood == pet::Mood::Restless) return "icon_dumbbell";
  if (mood == pet::Mood::Hungry) return "icon_bowl";
  if (game().weight(now()).weigh_in_due) return "icon_scale";
  return nullptr;
}

static void refresh_clock() {
  static const char* const kWeekdays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  pet::Time t = now();
  set_text(s_time, "%s", clock_text(pet::minute_of_day(t)).c_str());
  int year, month, day;
  pet::date_of(t, year, month, day);
  int weekday = pet::weekday_of_day((int)(t / pet::kDay));
  set_text(s_date, "%s %d %s", kWeekdays[weekday], day, kMonths[month - 1]);

  // On the always-on face the clock is grey (white wears the panel fastest) and moves every minute.
  bool dimmed = screen_dimmed();
  set_text_color(s_time, dimmed ? colors::dim : colors::text);
  int spot = dimmed ? (int)(t / 60) % (int)(sizeof(kClockDrift) / sizeof(kClockDrift[0])) : 0;
  if (spot == s_clock_spot) return;
  s_clock_spot = spot;
  for (lv_obj_t* text : {s_time, s_date_row}) {
    lv_obj_set_style_translate_x(text, kClockDrift[spot][0], 0);
    lv_obj_set_style_translate_y(text, kClockDrift[spot][1], 0);
  }
}

// The battery's symbol and charge (a lightning bolt while plugged in). Hidden when the device has no battery, and
// on the always-on face.
static void refresh_battery() {
  hal::Battery battery = hw().battery();
  show(s_battery, battery.present && !screen_dimmed());
  if (!battery.present) return;
  int percent = std::clamp(battery.percent, 0, 100);
  int level = 0;
  while (percent < kBatteryLevels[level]) level++;
  set_text(s_battery, "%s %d%%", battery.plugged_in ? LV_SYMBOL_CHARGE : kBatterySymbols[level], percent);
  bool low = percent <= kBatteryLowPercent && !battery.plugged_in;
  set_text_color(s_battery, low ? colors::alert : colors::dim);
}

static void refresh_rings() {
  pet::Game& g = game();
  pet::Time t = now();
  int today = pet::day_of(t);
  std::vector<const pet::Task*> tasks = g.tasks_today(t);
  int tasks_done = 0;
  for (const pet::Task* task : tasks)
    if (task->done_day == today) tasks_done++;
  int vitamins = (int)g.state.vitamins.size();
  int percent[4] = {
      100 * g.day(today).glasses() / g.state.water_goal,
      vitamins ? 100 * g.vitamins_taken(t) / vitamins : 100,
      100 * g.active_minutes_today(t) / g.state.activity_goal,
      tasks.empty() ? 0 : 100 * tasks_done / (int)tasks.size(),
  };
  for (int i = 0; i < 4; i++) lv_arc_set_value(s_rings[i], percent[i] > 100 ? 100 : percent[i]);

  // Ignored reminders and overdue tasks flash their ring.
  pet::Ignored left = g.ignored(t);
  bool task_overdue = false;
  for (const pet::Task* task : tasks)
    if (g.task_overdue(*task, t)) task_overdue = true;
  set_flashing(s_rings[0], left.water);
  set_flashing(s_rings[1], left.vitamin);
  set_flashing(s_rings[2], left.activity);
  set_flashing(s_rings[3], task_overdue);
  // No animation on the always-on face.
  set_chasing(s_activity_chevrons, g.activity_running() && !screen_dimmed(), kChaseSpeed);
}

static void refresh_chip() {
  pet::Game& g = game();
  pet::Time t = now();
  lv_obj_t* chip_text = button_label(s_chip);
  bool overdue = false; // the task shown is past its time: red and flashing
  if (g.state.activity.active) {
    int seconds = g.activity_elapsed(t);
    const char* symbol = g.activity_running() ? LV_SYMBOL_PLAY : LV_SYMBOL_PAUSE;
    set_text(chip_text, "%s %s  %02d:%02d", symbol, pet::kActivityTypes[g.state.activity.type], seconds / 60,
             seconds % 60);
    set_border_color(s_chip_row, colors::activity);
    s_chip_opens = &activity_page;
    s_chip_task_id = 0;
    show(s_chip_row, true);
  } else if (const pet::Task* task = g.next_task(t)) {
    if (task->due_minute >= 0)
      set_text(chip_text, "Next: %s  %s", task->title.c_str(), clock_text(task->due_minute).c_str());
    else
      set_text(chip_text, "Next: %s", task->title.c_str());
    overdue = g.task_overdue(*task, t);
    set_border_color(s_chip_row, overdue ? colors::alert : colors::tasks);
    s_chip_opens = &tasks_page;
    s_chip_task_id = task->id;
    show(s_chip_row, true);
  } else {
    s_chip_opens = nullptr;
    s_chip_task_id = 0;
    show(s_chip_row, false);
  }
  set_flashing(s_chip_row, overdue);
  show(s_chip_done, s_chip_task_id != 0);
}

static void refresh_buttons() {
  pet::Game& g = game();
  pet::Time t = now();
  const pet::DayLog& today = g.day(pet::day_of(t));
  set_text(s_water_text, "%d/%d", today.glasses(), g.state.water_goal);
  bool water_done = today.glasses() >= g.state.water_goal;
  lv_color_t water_fill = water_done ? lv_color_mix(colors::water, colors::panel, 70) : colors::panel;
  set_bg_color(s_water_button, water_fill);
  pet::Ignored left = g.ignored(t);
  set_flashing(s_water_button, left.water);
  set_flashing(s_vitamin_button, left.vitamin);

  int next = g.next_vitamin(t);
  if (next < 0) { // all taken
    set_text(s_vitamin_text, LV_SYMBOL_OK);
    button_fill(s_vitamin_button, lv_color_mix(colors::vitamins, colors::panel, 70), colors::text);
  } else if (g.vitamin_due(t)) {
    set_text(s_vitamin_text, "DUE");
    button_fill(s_vitamin_button, colors::vitamins, colors::ink);
  } else {
    set_text(s_vitamin_text, "%s", clock_text(g.state.vitamins[next].minute).c_str());
    button_fill(s_vitamin_button, colors::panel, colors::text);
  }
}

// The loot the trip brought home: "+80 XP  +32 coins" (skips are on a line of their own).
static std::string trip_earnings(const pet::TripReport& report) {
  if (report.xp == 0 && report.coins == 0) return "No loot";
  return format("+%d XP  +%d coins", report.xp, report.coins);
}

// What the exercise trip did: how far it got (or the treasure and extra miles), its souvenir, a personal best,
// and the loot.
static std::string exercise_report(const pet::Game& g, const pet::TripReport& report) {
  const pet::ExpeditionTheme& theme = g.trip_theme();
  std::string text = format("%d min  -  %s", report.minutes, theme.journey);
  if (report.treasure) {
    text += format("\nFound the %s", theme.treasure);
    if (report.extra_miles > 0) text += format("\n%s x%d", theme.extra, report.extra_miles);
  } else if (report.checkpoints > 0) {
    int reached = std::min(report.checkpoints, pet::balance::kMaxCheckpoints);
    text += format("\n%s %s  -  %d of %d", theme.checkpoints[reached - 1], theme.verb, reached,
                   std::max(reached, g.checkpoint_count()));
  } else {
    text += "\nTurned back before the first checkpoint";
  }
  std::string souvenir = pet::souvenir_name(g.state.focus.type, report.souvenir);
  if (!souvenir.empty()) text += format("\nSouvenir: %s", souvenir.c_str());
  if (report.best) text += "\nNew personal best!";
  return text + "\n" + trip_earnings(report);
}

// The report of the expedition just over. Returns false when there is none to show.
static bool refresh_trip_card(const pet::Game& g) {
  pet::TripKind kind = g.state.trip_unread;
  bool show_it = kind != pet::TripKind::None && !screen_dimmed();
  show(s_trip, show_it);
  if (!show_it) return false;
  if (kind == pet::TripKind::Exercise) {
    const pet::TripReport& report = g.state.focus.report;
    set_text(s_trip_heading, report.failed ? "Expedition cut short" : "Back from the expedition!");
    set_text_color(s_trip_heading, report.failed ? colors::alert : colors::gold);
    set_text(s_trip_body, "%s", exercise_report(g, report).c_str());
    return true;
  }
  const pet::TripReport& report = g.state.pomodoro.report;
  set_text(s_trip_heading, "Back from the expedition!");
  std::string skipped = report.skips > 0
                            ? format("\n%d skipped  -%d XP  -%d coins", report.skips, report.lost_xp, report.lost_coins)
                            : "";
  set_text(s_trip_body, "%d min of focus\n%d round bonus%s  -  %d task bonus%s\n%s%s", report.minutes, report.rounds,
           report.rounds == 1 ? "" : "es", report.tasks, report.tasks == 1 ? "" : "es", trip_earnings(report).c_str(),
           skipped.c_str());
  set_text_color(s_trip_heading, colors::gold);
  return true;
}

static void refresh_cat() {
  pet::Game& g = game();
  pet::Time t = now();

  // While you exercise, the dimmed face shows the cat exercising too, with what its expedition comes to next.
  bool expedition = g.state.focus.active;
  pet::TrailNext next = expedition ? g.trail_next(t) : pet::TrailNext{};
  if (screen_dimmed() && (expedition || g.activity_running())) {
    show(s_cat, true);
    show(s_icon, false);
    show(s_away_text, false);
    show(s_trip, false);
    show(s_away_clock, expedition);
    set_sprite(s_cat, cat_sprite("active", g.state.shown_stage));
    dress_cat(s_cat, g);
    if (expedition) set_text(s_away_clock, "%s  %02d:%02d", next.name.c_str(), next.seconds / 60, next.seconds % 60);
    return;
  }
  show(s_away_clock, false);

  // On an expedition (while you exercise, or in a focus session) the cat is away.
  bool focus_session = g.state.pomodoro.phase != pet::PomodoroPhase::Off;
  if (expedition || focus_session) {
    show(s_cat, false);
    show(s_icon, false);
    show(s_trip, false);
    show(s_away_text, true);
    if (expedition) {
      set_text(s_away_text, "Out on a %s\n%s in %02d:%02d\nLoot so far %d coins", g.trip_theme().journey,
               next.name.c_str(), next.seconds / 60, next.seconds % 60, g.state.focus.report.coins);
    } else {
      const pet::TripReport& report = g.state.pomodoro.report;
      set_text(s_away_text, "Out on a focus expedition\nLoot so far\n+%d XP  +%d coins", report.xp, report.coins);
    }
    return;
  }
  show(s_away_text, false);
  // Just back: the report stands in for the cat until it is tapped away.
  if (refresh_trip_card(g)) {
    show(s_cat, false);
    show(s_icon, false);
    return;
  }
  show(s_cat, true);

  pet::Mood mood = g.mood(t);
  const char* mood_text = mood_name(mood);
  const char* icon = resting_icon(mood);
  if (s_reaction_mood && lv_tick_get() < s_reaction_until) {
    mood_text = s_reaction_mood;
    icon = s_reaction_icon;
  } else {
    s_reaction_mood = nullptr;
  }

  set_sprite(s_cat, cat_sprite(mood_text, g.state.shown_stage));
  dress_cat(s_cat, g); // its fur colour and what it wears (the shop's Cat tab)
  s_icon_name = icon;
  // The icon flashes while it stands for an ignored reminder.
  pet::Ignored left = g.ignored(t);
  std::string name = icon ? icon : "";
  set_flashing(s_icon, (name == "icon_glass" && left.water) || (name == "icon_pill" && left.vitamin) ||
                           (name == "icon_scale" && left.weigh_in) || (name == "icon_dumbbell" && left.activity));
  if (icon) {
    set_sprite(s_icon, icon);
    bool tappable = name == "icon_scale" || name == "icon_dumbbell"; // tap to go and weigh in, or to move
    if (tappable)
      lv_obj_add_flag(s_icon, LV_OBJ_FLAG_CLICKABLE);
    else
      lv_obj_remove_flag(s_icon, LV_OBJ_FLAG_CLICKABLE);
    show(s_icon, true);
  } else {
    show(s_icon, false);
  }
}

// The streak flame (hidden with no streak) and the quest pips.
static void refresh_markers() {
  pet::Game& g = game();
  int streak = g.state.streaks.overall;
  std::string flame = flame_sprite(streak);
  show(s_flame, !flame.empty());
  show(s_streak, !flame.empty());
  if (!flame.empty()) set_sprite(s_flame, flame);
  set_text(s_streak, "%d", streak);

  std::vector<pet::Quest> quests = g.quests(now());
  for (int i = 0; i < 3; i++) {
    show(s_pips[i], i < (int)quests.size());
    set_bg_opa(s_pips[i], i < (int)quests.size() && quests[i].done ? LV_OPA_COVER : LV_OPA_TRANSP);
  }
}

// A picture whose sprite can change size (room items, the boss): resize it to fit the new picture.
static void set_sized_sprite(lv_obj_t* picture, const std::string& name) {
  set_sprite(picture, name);
  lv_obj_set_size(picture, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
}

static bool s_room_hidden = false; // the `room off` console command, to time drawing Home without its items

void debug_show_room(bool on) {
  s_room_hidden = !on;
  update();
}

// The room's items and wallpaper, the boss and a waiting present.
static void refresh_room() {
  pet::Game& g = game();
  show(s_room, !screen_dimmed() && !s_room_hidden);
  for (int spot = 0; spot < pet::kRoomSpots; spot++) {
    int item = g.placed_item((pet::RoomSpot)spot);
    if (item == s_room_shown[spot]) continue;
    s_room_shown[spot] = item;
    show(s_room_items[spot], item >= 0);
    if (item >= 0) set_sized_sprite(s_room_items[spot], item_sprite(item));
  }
  // The background: a scene (a whole other room) if one is chosen, else the room with its wallpaper.
  int background = g.scene() >= 0 ? g.scene() : g.wallpaper();
  if (background != s_background_shown) {
    s_background_shown = background;
    set_page_background(home_page, wallpaper_sprite(background));
  }

  const pet::Boss& boss = g.state.boss;
  bool boss_here = boss.hp > 0; // a beaten boss is gone until Monday
  show(s_boss, boss_here);
  show(s_boss_bar, boss_here);
  if (boss_here) {
    std::string picture = boss_sprite(boss.week, boss.hp, boss.max_hp);
    if (picture != s_boss_shown) {
      s_boss_shown = picture;
      set_sized_sprite(s_boss, picture);
    }
    lv_bar_set_value(s_boss_bar, boss.max_hp ? 100 * boss.hp / boss.max_hp : 0, LV_ANIM_OFF);
  }
  show(s_gift, g.state.room.gifts_waiting > 0);
}

// The pull-tab: the cat's health, red and flashing while it is sick. In quiet hours a gap opens after the left
// arrow, and the tab moves sideways until that gap is under the moon badge (centred on the screen).
static void refresh_pull_tab() {
  pet::Game& g = game();
  pet::Time t = now();
  int health = g.stats(t).health;
  bool sick = health < pet::balance::kSickHealth;
  set_text(s_pull_health, "%d", health);
  set_text_color(s_pull_health, sick ? colors::alert : colors::text);
  set_border_color(s_pull_tab, sick ? colors::alert : colors::pink);
  set_flashing(s_pull_tab, sick);

  bool quiet = g.quiet_hours(t);
  if (quiet != s_pull_tab_quiet) {
    s_pull_tab_quiet = quiet;
    show(s_pull_moon_room, quiet);
    show(s_pull_right_arrow, !quiet);
    lv_obj_set_style_pad_hor(s_pull_tab, quiet ? kPullTabQuietPad : kPullTabPad, 0);
  }
  int shift = 0;
  if (quiet) {
    lv_obj_update_layout(s_pull_tab); // the number's width may just have changed
    lv_area_t tab, room;
    lv_obj_get_coords(s_pull_tab, &tab);
    lv_obj_get_coords(s_pull_moon_room, &room);
    shift = (tab.x1 + tab.x2) / 2 - (room.x1 + room.x2) / 2;
  }
  if (lv_obj_get_style_translate_x(s_pull_tab, LV_PART_MAIN) != shift)
    lv_obj_set_style_translate_x(s_pull_tab, shift, 0);
}

static void refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  refresh_clock();
  refresh_bond_perks();
  show(s_full_face, !screen_dimmed());
  refresh_battery();
  refresh_room();
  refresh_rings();
  set_text(button_label(s_status), "%s - Lv %d - %d coin%s  " LV_SYMBOL_RIGHT, pet::life_stage_name(g.life_stage(t)),
           g.level(), g.state.wallet.coins, g.state.wallet.coins == 1 ? "" : "s");
  refresh_markers();
  refresh_chip();
  show(s_recap, g.recap_time(t));
  refresh_buttons();
  refresh_cat();
  refresh_pull_tab();
}

// ============================================================ Reactions to game events

static void on_event(const pet::Event& event) {
  using pet::EventType;
  switch (event.type) {
  case EventType::Drank:
    react("happy", "icon_glass", 2200);
    hop(12);
    break;
  case EventType::PillTaken:
    react("happy", "icon_pill", 2200);
    hop(12);
    break;
  case EventType::ActivityLogged:
    react("happy", "icon_sparkle", 3000);
    hop(20);
    break;
  case EventType::TaskDone:
    react("happy", "icon_check", kTaskDoneReactionMs);
    hop(20);
    spawn_heart();
    break;
  case EventType::WeightLogged:
    react("happy", "icon_scale", 2200);
    break;
  case EventType::Played:
    react("happy", "icon_heart", 2000);
    hop(24);
    spawn_heart();
    break;
  // Big moments: each has its own celebration over the screen (celebration.cpp); the cat joins in.
  case EventType::QuestDone:
    react("happy", "icon_sparkle", 2000);
    hop(16);
    break;
  case EventType::LevelUp:
    react("happy", "icon_coin", 3000);
    hop(32);
    break;
  case EventType::PerfectDay:
    react("happy", "icon_heart", 4000);
    hop(28);
    for (int i = 0; i < 3; i++) spawn_heart();
    break;
  case EventType::BossDefeated:
    react("active", "icon_sparkle", 3000);
    hop(32);
    break;
  case EventType::WeightMilestone:
  case EventType::NewBestShape:
  case EventType::StageChanged:
  case EventType::PlanWeekMet:
  case EventType::FocusDone:
    react("happy", "icon_sparkle", 3000);
    hop(24);
    break;
  case EventType::BossHit:
    hit_boss(event.value);
    break;
  case EventType::GiftFound:
    react("happy", "icon_sparkle", 2500);
    hop(24);
    break;
  case EventType::GiftOpened:
  case EventType::BossLoot:
  case EventType::ItemBought:
    react("happy", "icon_heart", 3000);
    hop(20);
    break;
  case EventType::FocusFailed:
  case EventType::ActivityDiscarded:
    react("sad", nullptr, 2500);
    break;
  default:
    break;
  }
}

const Page home_page = {
    .name = "Home",
    .create = create,
    .refresh = refresh,
    .on_event = on_event,
    .background = "view_home",
};

} // namespace ui
