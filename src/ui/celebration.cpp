// Celebrations: each big moment gets its own animation and sound, so a level-up, a Perfect Day and a boss
// beaten each feel different from logging a glass of water.
//
//   Quest       sparkles burst from the cat (the quest's own pop-up says which one)
//   LevelUp     a gold banner and a shower of coins
//   PerfectDay  a pink banner and confetti in the four habit colours
//   KnockOut    the boss shakes, a flash, a red "K.O." banner, and the boss falls away
//   Milestone   a green banner and hearts floating up (weight milestones, plan weeks on target)
//   Gift        a present wobbles, a flash, and what was inside pops out over a gold banner (gifts, boss loot)
//
// They are drawn above everything (pages, overlays and pop-ups) and take no touches. Several can come from one
// tap (a glass that finishes a quest, a Perfect Day and a level), so they wait in a queue and play in turn.
// While the screen is dimmed there is nobody watching: the message shows as a plain pop-up instead, unless the
// event also wakes the screen (a focus round's bonus), so the celebration plays as the screen lights up.
// Which event gets which celebration, and its words and sound, is in notifications.cpp.
#include <cstdlib>
#include <deque>

#include "ui/ui.hpp"

namespace ui {

static const uint32_t kQuestMs = 1000; // how long each celebration holds the queue
static const uint32_t kBigMs = 2800;
static const uint32_t kBannerInMs = 350;
static const uint32_t kBannerOutMs = 350;

// ============================================================ Widgets
static lv_obj_t* s_layer;   // full screen, above everything
static lv_obj_t* s_pieces;  // the short-lived pieces that fly about (under the banner, so it stays readable)
static lv_obj_t* s_banner;  // the heading and message in a rounded box
static lv_obj_t* s_heading; // "Level up!"
static lv_obj_t* s_message; // "Now level 6"

// ============================================================ State
struct Waiting {
  Celebration kind;
  std::string heading, message;
  const char* sound;
  std::string picture;
};
static std::deque<Waiting> s_waiting;
static uint32_t s_busy_until = 0; // when the celebration on screen is over

// ============================================================ Moving things

static void set_x(void* widget, int32_t x) {
  lv_obj_set_style_translate_x((lv_obj_t*)widget, x, 0);
}
static void set_y(void* widget, int32_t y) {
  lv_obj_set_style_translate_y((lv_obj_t*)widget, y, 0);
}
static void set_opa(void* widget, int32_t opa) {
  lv_obj_set_style_opa((lv_obj_t*)widget, (lv_opa_t)opa, 0);
}
static void set_scale(void* widget, int32_t scale) {
  lv_obj_set_style_transform_scale((lv_obj_t*)widget, scale, 0);
}

static void animate(lv_obj_t* widget, lv_anim_exec_xcb_t exec, int32_t from, int32_t to, uint32_t ms, uint32_t delay_ms,
                    lv_anim_path_cb_t path, bool delete_after = false) {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, widget);
  lv_anim_set_exec_cb(&a, exec);
  lv_anim_set_values(&a, from, to);
  lv_anim_set_duration(&a, ms);
  lv_anim_set_delay(&a, delay_ms);
  lv_anim_set_path_cb(&a, path);
  if (delete_after) lv_anim_set_completed_cb(&a, [](lv_anim_t* done) { lv_obj_delete_async((lv_obj_t*)done->var); });
  lv_anim_start(&a);
}

// A short-lived piece (a sprite or a square of confetti) placed `x, y` from the centre. It moves by `dx, dy`
// over `ms` after `delay_ms`, fades out over the second half, and deletes itself. `fall` makes the drop
// speed up, like gravity.
static void fly(lv_obj_t* piece, int x, int y, int dx, int dy, uint32_t ms, uint32_t delay_ms, bool fall) {
  lv_obj_remove_flag(piece, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(piece, LV_ALIGN_CENTER, x, y);
  animate(piece, set_x, 0, dx, ms, delay_ms, lv_anim_path_ease_out);
  animate(piece, set_y, 0, dy, ms, delay_ms, fall ? lv_anim_path_ease_in : lv_anim_path_ease_out);
  animate(piece, set_opa, LV_OPA_COVER, LV_OPA_TRANSP, ms / 2, delay_ms + ms / 2, lv_anim_path_linear, true);
}

static int random_between(int low, int high) {
  return low + std::rand() % (high - low + 1);
}

// Where piece `i` of `count` in a burst ends up: spread evenly round a circle, about `distance` px out.
static void burst_offset(int i, int count, int distance, int& dx, int& dy) {
  // A 16-step circle is enough for pixel art and needs no trigonometry.
  static const int kCircle[16][2] = {{100, 0},  {92, 38},  {71, 71},  {38, 92},   {0, 100},   {-38, 92},
                                     {-71, 71}, {-92, 38}, {-100, 0}, {-92, -38}, {-71, -71}, {-38, -92},
                                     {0, -100}, {38, -92}, {71, -71}, {92, -38}};
  int step = (i * 16 / count + std::rand() % 2) % 16;
  int length = distance * random_between(70, 110) / 100;
  dx = kCircle[step][0] * length / 100;
  dy = kCircle[step][1] * length / 100;
}

static lv_obj_t* confetti(lv_color_t color) {
  lv_obj_t* square = lv_obj_create(s_pieces);
  lv_obj_remove_style_all(square);
  int size = random_between(3, 5) * kSpriteScale;
  lv_obj_set_size(square, size, size);
  lv_obj_set_style_bg_color(square, color, 0);
  lv_obj_set_style_bg_opa(square, LV_OPA_COVER, 0);
  return square;
}

// A white flash over the whole screen, for an impact.
static void flash(uint32_t delay_ms) {
  lv_obj_t* white = lv_obj_create(s_pieces);
  lv_obj_remove_style_all(white);
  lv_obj_set_size(white, kScreen, kScreen);
  lv_obj_set_style_bg_color(white, colors::text, 0);
  lv_obj_set_style_bg_opa(white, LV_OPA_COVER, 0);
  lv_obj_remove_flag(white, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_opa(white, LV_OPA_TRANSP, 0);
  animate(white, set_opa, LV_OPA_50, LV_OPA_TRANSP, 300, delay_ms, lv_anim_path_ease_out, true);
}

// The banner pops in after `delay_ms` (from small, overshooting a little), stays, and fades out before `total_ms`
// is up. It stays hidden until it pops in: a scaled widget is drawn through a layer of its own, and LVGL keeps
// asking for memory for one it can't make at a scale of 0.
static void show_banner(const Waiting& celebration, lv_color_t color, uint32_t delay_ms, uint32_t total_ms) {
  set_text(s_heading, "%s", celebration.heading.c_str());
  set_text_color(s_heading, color);
  set_text(s_message, "%s", celebration.message.c_str());
  show(s_message, !celebration.message.empty());
  lv_obj_set_style_border_color(s_banner, color, 0);
  lv_obj_set_style_opa(s_banner, LV_OPA_COVER, 0);
  show(s_banner, false);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, s_banner);
  lv_anim_set_exec_cb(&a, set_scale);
  lv_anim_set_values(&a, LV_SCALE_NONE / 10, LV_SCALE_NONE);
  lv_anim_set_duration(&a, kBannerInMs);
  lv_anim_set_delay(&a, delay_ms);
  lv_anim_set_early_apply(&a, false);
  lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
  lv_anim_set_start_cb(&a, [](lv_anim_t* started) {
    set_scale(started->var, LV_SCALE_NONE / 10);
    show((lv_obj_t*)started->var, true);
  });
  lv_anim_start(&a);
  animate(s_banner, set_opa, LV_OPA_COVER, LV_OPA_TRANSP, kBannerOutMs, total_ms - kBannerOutMs, lv_anim_path_linear);
}

// ============================================================ The celebrations

static void play_quest() {
  for (int i = 0; i < 8; i++) {
    int dx, dy;
    burst_offset(i, 8, 130, dx, dy);
    fly(sprite(s_pieces, "icon_sparkle", 1), 0, 30, dx, dy, 900, 0, false);
  }
}

static void play_level_up(const Waiting& celebration) {
  show_banner(celebration, colors::gold, 0, kBigMs);
  for (int i = 0; i < 16; i++) { // coins rain down from above the top edge
    int x = random_between(-170, 170);
    fly(sprite(s_pieces, "icon_coin", 1), x, -260, random_between(-20, 20), 520, 1400, (uint32_t)(i * 70), true);
  }
}

static void play_perfect_day(const Waiting& celebration) {
  show_banner(celebration, colors::pink, 0, kBigMs);
  const lv_color_t habit_colors[] = {colors::water, colors::vitamins, colors::activity, colors::tasks};
  for (int i = 0; i < 28; i++) { // two bursts of confetti that fall as they spread
    int dx, dy;
    burst_offset(i, 14, 190, dx, dy);
    fly(confetti(habit_colors[i % 4]), 0, 0, dx, dy + 120, 1500, (uint32_t)(i / 14 * 500), true);
  }
}

static void play_knock_out(const Waiting& celebration) {
  lv_obj_t* boss = sprite(s_pieces, celebration.picture.empty() ? "boss_blob" : celebration.picture, kSpriteScale);
  lv_obj_remove_flag(boss, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(boss, LV_ALIGN_CENTER, 0, 20);
  // Shake, as the last hit lands...
  lv_anim_t shake;
  lv_anim_init(&shake);
  lv_anim_set_var(&shake, boss);
  lv_anim_set_exec_cb(&shake, set_x);
  lv_anim_set_values(&shake, -12, 12);
  lv_anim_set_duration(&shake, 70);
  lv_anim_set_reverse_duration(&shake, 70);
  lv_anim_set_repeat_count(&shake, 4);
  lv_anim_start(&shake);
  // ...then a flash, the K.O. banner, dust, and the boss drops off the screen.
  const uint32_t hit_ms = 600;
  flash(hit_ms);
  show_banner(celebration, colors::alert, hit_ms, kBigMs);
  for (int i = 0; i < 12; i++) {
    int dx, dy;
    burst_offset(i, 12, 150, dx, dy);
    fly(confetti(i % 2 ? colors::dim : colors::panel), 0, 40, dx, dy, 900, hit_ms, false);
  }
  animate(boss, set_y, 0, 320, 900, hit_ms + 500, lv_anim_path_ease_in);
  animate(boss, set_opa, LV_OPA_COVER, LV_OPA_TRANSP, 900, hit_ms + 500, lv_anim_path_linear, true);
}

static void play_milestone(const Waiting& celebration) {
  show_banner(celebration, colors::vitamins, 0, kBigMs);
  for (int i = 0; i < 10; i++) { // hearts float up from the bottom
    int x = random_between(-150, 150);
    fly(sprite(s_pieces, "icon_heart", 1), x, 200, random_between(-30, 30), -340, 1800, (uint32_t)(i * 110), false);
  }
}

static void play_gift(const Waiting& celebration) {
  const int y = -130;            // above the banner
  const uint32_t open_ms = 700;  // the present wobbles this long, then opens
  for (int i = 0; i < 10; i++) { // made first, so the present hides them until it opens
    int dx, dy;
    burst_offset(i, 10, 120, dx, dy);
    fly(sprite(s_pieces, "icon_sparkle", 1), 0, y, dx, dy, 900, open_ms, false);
  }
  lv_obj_t* present = sprite(s_pieces, "icon_gift", kSpriteScale);
  lv_obj_remove_flag(present, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(present, LV_ALIGN_CENTER, 0, y);
  lv_anim_t wobble;
  lv_anim_init(&wobble);
  lv_anim_set_var(&wobble, present);
  lv_anim_set_exec_cb(&wobble, set_x);
  lv_anim_set_values(&wobble, -8, 8);
  lv_anim_set_duration(&wobble, 90);
  lv_anim_set_reverse_duration(&wobble, 90);
  lv_anim_set_repeat_count(&wobble, 3);
  lv_anim_start(&wobble);
  animate(present, set_opa, LV_OPA_COVER, LV_OPA_TRANSP, 120, open_ms, lv_anim_path_linear, true);
  flash(open_ms);

  // What was inside springs up as the present opens, and fades with the banner.
  lv_obj_t* inside = sprite(s_pieces, celebration.picture.empty() ? "icon_coin" : celebration.picture, kSpriteScale);
  lv_obj_remove_flag(inside, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(inside, LV_ALIGN_CENTER, 0, y);
  show(inside, false);
  lv_anim_t pop;
  lv_anim_init(&pop);
  lv_anim_set_var(&pop, inside);
  lv_anim_set_exec_cb(&pop, set_y);
  lv_anim_set_values(&pop, 30, 0);
  lv_anim_set_duration(&pop, 350);
  lv_anim_set_delay(&pop, open_ms);
  lv_anim_set_early_apply(&pop, false);
  lv_anim_set_path_cb(&pop, lv_anim_path_overshoot);
  lv_anim_set_start_cb(&pop, [](lv_anim_t* started) { show((lv_obj_t*)started->var, true); });
  lv_anim_start(&pop);
  animate(inside, set_opa, LV_OPA_COVER, LV_OPA_TRANSP, kBannerOutMs, kBigMs - kBannerOutMs, lv_anim_path_linear, true);
  show_banner(celebration, colors::gold, open_ms, kBigMs);
}

static void play_next() {
  if (s_waiting.empty()) return;
  Waiting celebration = std::move(s_waiting.front());
  s_waiting.pop_front();
  if (celebration.sound) sound(celebration.sound);
  uint32_t ms = kBigMs;
  switch (celebration.kind) {
  case Celebration::Quest:
    play_quest();
    toast(celebration.message);
    ms = kQuestMs;
    break;
  case Celebration::LevelUp:
    play_level_up(celebration);
    break;
  case Celebration::PerfectDay:
    play_perfect_day(celebration);
    break;
  case Celebration::KnockOut:
    play_knock_out(celebration);
    break;
  case Celebration::Milestone:
    play_milestone(celebration);
    break;
  case Celebration::Gift:
    play_gift(celebration);
    break;
  case Celebration::None:
    ms = 0;
    break;
  }
  s_busy_until = lv_tick_get() + ms;
}

// ============================================================ Used by notifications.cpp

void celebrate(Celebration kind, const std::string& heading, const std::string& message, const char* sound_name,
               const std::string& picture, bool waking) {
  if (screen_dimmed() && !waking) { // nobody is watching: a plain pop-up, and the sound
    toast(heading.empty() ? message : heading + " " + message);
    if (sound_name) sound(sound_name);
    return;
  }
  s_waiting.push_back({kind, heading, message, sound_name, picture});
  if (lv_tick_get() >= s_busy_until) play_next();
}

void celebration_init() {
  s_layer = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(s_layer);
  lv_obj_set_size(s_layer, kScreen, kScreen);
  lv_obj_remove_flag(s_layer, LV_OBJ_FLAG_CLICKABLE); // touches go through to what is underneath
  lv_obj_remove_flag(s_layer, LV_OBJ_FLAG_SCROLLABLE);
  s_pieces = container(s_layer);

  s_banner = lv_obj_create(s_layer);
  lv_obj_remove_style_all(s_banner);
  lv_obj_set_size(s_banner, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(s_banner, colors::panel, 0);
  lv_obj_set_style_bg_opa(s_banner, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(s_banner, 3, 0);
  lv_obj_set_style_radius(s_banner, 24, 0);
  lv_obj_set_style_pad_hor(s_banner, 28, 0);
  lv_obj_set_style_pad_ver(s_banner, 14, 0);
  lv_obj_set_style_pad_row(s_banner, 4, 0);
  lv_obj_set_flex_flow(s_banner, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_banner, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_transform_pivot_x(s_banner, lv_pct(50), 0); // grow from the middle
  lv_obj_set_style_transform_pivot_y(s_banner, lv_pct(50), 0);
  lv_obj_remove_flag(s_banner, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_align(s_banner, LV_ALIGN_CENTER, 0, -20);
  s_heading = label(s_banner, &lv_font_montserrat_28, colors::gold);
  s_message = label(s_banner, &lv_font_montserrat_16, colors::text);
  lv_label_set_long_mode(s_message, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_max_width(s_message, 280, 0);
  lv_obj_set_width(s_message, LV_SIZE_CONTENT);
  show(s_banner, false);

  // Ten times a second: hide the banner when its celebration is over, and start the next one.
  lv_timer_create(
      [](lv_timer_t*) {
        if (lv_tick_get() < s_busy_until) return;
        if (!lv_obj_has_flag(s_banner, LV_OBJ_FLAG_HIDDEN)) show(s_banner, false);
        play_next();
      },
      100, nullptr);
}

} // namespace ui
