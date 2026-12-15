// Activity: a live exercise timer. Two views on one page:
//   - idle: pick a type (Walk, Weights, ...) and press Start
//   - live: the running clock with Pause/Resume, Finish, and (when paused) Hold to discard
// While a session runs, chevrons (> > >) light up one after another along the ring, in the
// direction it fills.
#include <algorithm>

#include "ui/page.hpp"

namespace ui {

static const int kTypeButtons = 4;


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
static lv_obj_t* s_chevrons; // chase along the ring while a session runs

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
  on_click(start, [] {
    int type = s_chosen_type >= 0 ? s_chosen_type : game().state.last_activity_type;
    game().activity_start(type, now());
    s_chosen_type = -1;
  });
}

static void create_live_view(lv_obj_t* tile) {
  s_live = container(tile);
  s_type = label(s_live, &lv_font_montserrat_16, colors::activity);
  lv_obj_align(s_type, LV_ALIGN_TOP_MID, 0, 78);
  s_clock = label(s_live, &lv_font_montserrat_48, colors::text);
  lv_obj_align(s_clock, LV_ALIGN_TOP_MID, 0, 100);
  s_live_today = label(s_live, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_live_today, LV_ALIGN_TOP_MID, 0, 156);
  lv_obj_t* disc = backdrop(s_live, 112);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, 10);
  s_cat = sprite(s_live, "cat_active_s0", 1);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, 4);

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
    return;
  }

  bool running = session.paused_at == 0;
  const char* type = pet::kActivityTypes[session.type];
  if (running)
    set_text(s_type, "%s", type);
  else
    set_text(s_type, "%s  -  PAUSED", type);
  set_text_color(s_type, running ? colors::activity : colors::gold);

  int seconds = g.activity_elapsed(t);
  if (seconds >= 3600)
    set_text(s_clock, "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
  else
    set_text(s_clock, "%02d:%02d", seconds / 60, seconds % 60);
  set_text_color(s_clock, running ? colors::text : colors::dim);

  set_text(s_live_today, "Today %d / %d min", today, g.state.activity_goal);
  set_sprite(s_cat, cat_sprite(running ? "active" : "idle", g.state.shown_stage));
  set_text(button_label(s_pause), running ? LV_SYMBOL_PAUSE " Pause" : LV_SYMBOL_PLAY " Resume");
  button_fill(s_pause, running ? colors::panel : colors::activity, running ? colors::text : colors::ink);
  show(s_discard, !running); // only discard a paused session
}

const Page activity_page = {
    .name = "Activity",
    .create = create,
    .refresh = refresh,
    .background = "view_2",
};

} // namespace ui
