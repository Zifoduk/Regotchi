// Activity: a live exercise timer. Two views on one page:
//   - idle: pick a type (Walk, Weights, ...) and press Start
//   - live: the running clock with Pause/Resume, Finish, and (when paused) Hold to discard
// While a session runs, chevrons (> > >) light up one after another along the ring, in the
// direction it fills.
// The session is also the cat's expedition, themed after the activity type (a nature walk, an iron dungeon, a
// dance-off, an adventure; game/features/focus.cpp), in the theme's colour: under the clock a trail with a dot
// per checkpoint and a bigger one for the treasure fills as you exercise, with a line saying what comes next
// (a checkpoint, the treasure, then extra miles) and the loot so far. Each checkpoint reached gets a banner
// (notifications.cpp), then its dot turns gold and pops. The idle view shows the chosen type's personal best and
// how many of its souvenirs have been found.
#include <algorithm>

#include "ui/page.hpp"

namespace ui {

static const int kTypeButtons = 4;
static const int kTrailWidth = 220;
static const int kTrailY = 180; // the trail's middle, between the line under the clock and the cat
static const int kDotSize = 14, kTreasureSize = 20;
static const int kDots = pet::balance::kMaxCheckpoints + 1; // the checkpoints, then the treasure
// Each activity type's expedition colour, in kActivityTypes order: Walk, Weights, Dance, Other.
static const lv_color_t kThemeColors[] = {colors::vitamins, colors::activity, colors::tasks, colors::gold};
static const uint32_t kPopDelayMs = 3000; // a checkpoint's dot pops after its banner (celebration.cpp) has gone

// ============================================================ Widgets
static lv_obj_t* s_ring; // today's minutes against the goal

static lv_obj_t* s_idle; // the idle view
static lv_obj_t* s_today;
static lv_obj_t* s_type_buttons[kTypeButtons];

static lv_obj_t* s_live; // the live view
static lv_obj_t* s_type;
static lv_obj_t* s_clock;
static lv_obj_t* s_live_today;
static lv_obj_t* s_cat;
static lv_obj_t* s_pause;
static lv_obj_t* s_discard;
static lv_obj_t* s_chevrons;          // chase along the ring while a session runs
static lv_obj_t* s_trail;             // the expedition's trail: a bar that fills as you exercise ...
static lv_obj_t* s_trail_dots[kDots]; // ... with a dot for each checkpoint and the treasure
static lv_obj_t* s_records;           // idle: the chosen type's personal best and souvenirs

// ============================================================ Page state
static int s_chosen_type = -1; // -1 = not chosen: use the last type you did

static void create_idle_view(lv_obj_t* tile) {
  s_idle = container(tile);
  s_today = label(s_idle, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_today, LV_ALIGN_TOP_MID, 0, 80);

  for (int i = 0; i < kTypeButtons && i < pet::kActivityTypeCount; i++) {
    s_type_buttons[i] = button(s_idle, pet::kActivityTypes[i], colors::activity, 136, 50);
    int x = (i % 2) ? 72 : -72; // two columns
    int y = -58 + (i / 2) * 60; // two rows
    lv_obj_align(s_type_buttons[i], LV_ALIGN_CENTER, x, y);
    on_click(s_type_buttons[i], [i] {
      s_chosen_type = i;
      sound("tap");
    });
  }

  lv_obj_t* start = button(s_idle, LV_SYMBOL_PLAY "\nStart", colors::activity, 112, 112);
  lv_obj_set_style_radius(start, LV_RADIUS_CIRCLE, 0);
  button_fill(start, colors::activity, colors::ink);
  lv_obj_align(start, LV_ALIGN_CENTER, 0, 100);
  s_records = label(s_idle, &lv_font_montserrat_14, colors::gold);
  lv_obj_align(s_records, LV_ALIGN_TOP_MID, 0, 396);
  on_click(start, [] {
    int type = s_chosen_type >= 0 ? s_chosen_type : game().state.last_activity_type;
    game().activity_start(type, now());
    s_chosen_type = -1;
  });
}

static lv_color_t theme_color(int type) {
  return kThemeColors[std::clamp(type, 0, (int)(sizeof(kThemeColors) / sizeof(kThemeColors[0])) - 1)];
}

// The trail: a thin bar with dots on it, placed by refresh_trail() (how many depends on the trip).
static void create_trail(lv_obj_t* parent) {
  s_trail = bar(parent, kTrailWidth, 4, colors::gold);
  lv_obj_align(s_trail, LV_ALIGN_TOP_MID, 0, kTrailY - 2);
  for (int i = 0; i < kDots; i++) {
    lv_obj_t* dot = lv_obj_create(parent);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, kDotSize, kDotSize);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dot, 2, 0);
    lv_obj_remove_flag(dot, LV_OBJ_FLAG_CLICKABLE);
    s_trail_dots[i] = dot;
  }
}

static void set_scale(void* widget, int32_t scale) {
  lv_obj_set_style_transform_scale((lv_obj_t*)widget, scale, 0);
}

// A checkpoint (or the treasure, dot `count`) reached: its dot pops, once the banner over the middle of the screen
// has gone, so it is seen.
static void pop_dot(int index) {
  if (index < 0 || index >= kDots) return;
  lv_anim_t pop;
  lv_anim_init(&pop);
  lv_anim_set_var(&pop, s_trail_dots[index]);
  lv_anim_set_exec_cb(&pop, set_scale);
  lv_anim_set_values(&pop, LV_SCALE_NONE, LV_SCALE_NONE * 2);
  lv_anim_set_duration(&pop, 250);
  lv_anim_set_reverse_duration(&pop, 250);
  lv_anim_set_repeat_count(&pop, 3);
  lv_anim_set_delay(&pop, kPopDelayMs);
  lv_anim_start(&pop);
}

static void create_live_view(lv_obj_t* tile) {
  s_live = container(tile);
  s_type = label(s_live, &lv_font_montserrat_16, colors::activity);
  lv_obj_align(s_type, LV_ALIGN_TOP_MID, 0, 78);
  s_clock = label(s_live, &lv_font_montserrat_48, colors::text);
  lv_obj_align(s_clock, LV_ALIGN_TOP_MID, 0, 100);
  s_live_today = label(s_live, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_live_today, LV_ALIGN_TOP_MID, 0, 154);
  create_trail(s_live);
  lv_obj_t* disc = backdrop(s_live, 112);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, 16);
  s_cat = sprite(s_live, "cat_active_s0", 1);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, 10);

  s_pause = button(s_live, "", colors::activity, 128, 54);
  lv_obj_align(s_pause, LV_ALIGN_CENTER, -70, 104);
  on_click(s_pause, [] {
    if (game().activity_running())
      game().activity_pause(now());
    else
      game().activity_resume(now());
  });

  lv_obj_t* finish = button(s_live, LV_SYMBOL_OK " Finish", colors::vitamins, 128, 54);
  button_fill(finish, colors::vitamins, colors::ink);
  lv_obj_align(finish, LV_ALIGN_CENTER, 70, 104);
  on_click(finish, [] {
    game().activity_finish(now());
    go_home();
  });

  s_discard = button(s_live, LV_SYMBOL_TRASH " Hold to discard", colors::alert, 200, 36);
  lv_obj_set_style_border_width(s_discard, 1, 0);
  lv_obj_set_style_text_font(button_label(s_discard), &lv_font_montserrat_14, 0);
  lv_obj_align(s_discard, LV_ALIGN_CENTER, 0, 158);
  on_hold(s_discard, "Hold to discard this activity", [] { game().activity_discard(now()); });

  s_chevrons = ring_chevrons(s_live, s_ring);
}

static void create(lv_obj_t* tile) {
  s_ring = page_ring(tile, colors::activity);
  page_title(tile, "Activity");
  create_idle_view(tile);
  create_live_view(tile);
}

// One dot of the trail: where it sits (`at` of `length` exercise seconds), its size, and whether it is reached.
static void place_dot(lv_obj_t* dot, int at, int length, int size, bool reached, lv_color_t color) {
  lv_obj_set_size(dot, size, size);
  lv_obj_set_style_transform_pivot_x(dot, size / 2, 0);
  lv_obj_set_style_transform_pivot_y(dot, size / 2, 0);
  lv_obj_align(dot, LV_ALIGN_TOP_MID, -kTrailWidth / 2 + kTrailWidth * at / std::max(1, length), kTrailY - size / 2);
  set_border_color(dot, color);
  set_bg_color(dot, reached ? colors::gold : colors::panel);
  show(dot, true);
}

// The trail fills as you exercise, in the theme's colour; reached dots are gold. The line above it says what comes
// next and what the cat has found.
static void refresh_trail(const pet::Game& g, pet::Time t, int today) {
  const pet::Focus& trip = g.state.focus;
  show(s_trail, trip.active);
  for (lv_obj_t* dot : s_trail_dots) show(dot, false);
  if (!trip.active) { // only a save from before expeditions lasted the whole activity
    set_text(s_live_today, "Today %d / %d min", today, g.state.activity_goal);
    set_text_color(s_live_today, colors::dim);
    return;
  }
  lv_color_t color = theme_color(trip.type);
  const pet::TripReport& report = trip.report;
  int length = std::max(1, g.focus_trip_seconds());
  int count = g.checkpoint_count();
  for (int i = 0; i < count; i++)
    place_dot(s_trail_dots[i], g.checkpoint_seconds(i + 1), length, kDotSize, i < report.checkpoints, color);
  place_dot(s_trail_dots[count], length, length, kTreasureSize, report.treasure, color);
  lv_obj_set_style_bg_color(s_trail, color, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s_trail, color, LV_PART_INDICATOR);
  lv_bar_set_value(s_trail, std::min(100, 100 * g.activity_elapsed(t) / length), LV_ANIM_OFF);

  pet::TrailNext next = g.trail_next(t);
  std::string loot = report.coins > 0 ? format("  -  loot %d coins", report.coins) : "";
  set_text(s_live_today, "%s in %02d:%02d%s", next.name.c_str(), next.seconds / 60, next.seconds % 60, loot.c_str());
  set_text_color(s_live_today, color);
}

// Idle: the chosen type's personal best and souvenirs.
static void refresh_records(const pet::Game& g, int type) {
  int best = type >= 0 && type < pet::kActivityTypeSlots ? g.state.best_minutes[type] : 0;
  std::string best_text = best > 0 ? format("Best %d min", best) : std::string("No best yet");
  set_text(s_records, "%s  -  souvenirs %d / %d", best_text.c_str(), g.souvenirs_found(type),
           g.souvenirs_possible(type));
  set_text_color(s_records, theme_color(type));
}

static void refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  int today = g.active_minutes_today(t);
  lv_arc_set_value(s_ring, std::min(100, 100 * today / std::max(1, g.state.activity_goal)));
  set_flashing(s_ring, g.ignored(t).activity); // the daily reminder was ignored

  const pet::ActivitySession& session = g.state.activity;
  show(s_idle, !session.active);
  show(s_live, session.active);
  set_chasing(s_chevrons, g.activity_running());

  if (!session.active) {
    set_text(s_today, "Today %d / %d min  -  streak %d", today, g.state.activity_goal, g.state.streaks.activity);
    int selected = s_chosen_type >= 0 ? s_chosen_type : g.state.last_activity_type;
    for (int i = 0; i < kTypeButtons && i < pet::kActivityTypeCount; i++) {
      bool on = i == selected;
      button_fill(s_type_buttons[i], on ? colors::activity : colors::panel, on ? colors::ink : colors::text);
    }
    refresh_records(g, selected);
    return;
  }

  bool running = session.paused_at == 0;
  const char* journey = pet::expedition_theme(session.type).journey;
  const char* best = g.state.focus.active && g.state.focus.report.best ? "  -  new best!" : "";
  if (running)
    set_text(s_type, "%s%s", journey, best);
  else
    set_text(s_type, "%s  -  PAUSED", journey);
  set_text_color(s_type, running ? theme_color(session.type) : colors::gold);

  int seconds = g.activity_elapsed(t);
  if (seconds >= 3600)
    set_text(s_clock, "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
  else
    set_text(s_clock, "%02d:%02d", seconds / 60, seconds % 60);
  set_text_color(s_clock, running ? colors::text : colors::dim);

  refresh_trail(g, t, today);
  set_sprite(s_cat, cat_sprite(running ? "active" : "idle", g.state.shown_stage));
  dress_cat(s_cat, g);
  set_text(button_label(s_pause), running ? LV_SYMBOL_PAUSE " Pause" : LV_SYMBOL_PLAY " Resume");
  button_fill(s_pause, running ? colors::panel : colors::activity, running ? colors::text : colors::ink);
  show(s_discard, !running); // only discard a paused session
}

// A checkpoint or the treasure reached gets its moment on the trail. A session that finished on its own (paused and
// forgotten) goes Home, like Finish does.
static void on_event(const pet::Event& event) {
  if (event.type == pet::EventType::Checkpoint) pop_dot(game().state.focus.report.checkpoints - 1);
  if (event.type == pet::EventType::FocusDone) pop_dot(game().checkpoint_count()); // the treasure
  bool over = event.type == pet::EventType::ActivityLogged || event.type == pet::EventType::ActivityTooShort;
  if (over && showing(activity_page)) go_home();
}

const Page activity_page = {
    .name = "Activity",
    .create = create,
    .refresh = refresh,
    .on_event = on_event,
    .background = "view_activity",
};

} // namespace ui
