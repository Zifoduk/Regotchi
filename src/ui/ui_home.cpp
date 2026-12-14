// Home: the watch face and the main way to interact. Water and vitamins are one
// tap each; a chip links to the next task or the running activity timer; the
// status line opens the Progress sheet.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/balance.hpp"
#include "ui/ui.hpp"

namespace ui {

namespace B = pet::balance;

static lv_obj_t* s_tile;
static lv_obj_t* s_rings[4];  // water, vitamins, activity, tasks
static lv_obj_t* s_time;
static lv_obj_t* s_date;
static lv_obj_t* s_chip;
static lv_obj_t* s_chip_label;
static lv_obj_t* s_cat;
static lv_obj_t* s_icon;
static lv_obj_t* s_focus;
static lv_obj_t* s_status;
static lv_obj_t* s_water_btn;
static lv_obj_t* s_water_label;
static lv_obj_t* s_vit_btn;
static lv_obj_t* s_vit_label;

static const char* s_icon_name = nullptr;  // what the status icon shows (it is tappable for some)
static int s_chip_target = -1;             // page the chip opens

// A short-lived "reaction" shown instead of the cat's resting mood.
static const char* s_react_mood = nullptr;
static const char* s_react_icon = nullptr;
static uint32_t s_react_until = 0;

static bool s_hopping = false;
static int s_bob = 0;
static int s_pet_distance = 0;

static const char* mood_name(pet::Mood m) {
  switch (m) {
    case pet::Mood::Happy: return "happy";
    case pet::Mood::Active: return "active";
    case pet::Mood::Sleep: return "sleep";
    case pet::Mood::Sad: return "sad";
    case pet::Mood::Sick: return "sick";
    default: return "idle";
  }
}

static void react(const char* mood, const char* icon, uint32_t ms) {
  s_react_mood = mood;
  s_react_icon = icon;
  s_react_until = lv_tick_get() + ms;
}

// ------------------------------------------------------------------ animation

static void set_translate_y(void* obj, int32_t v) { lv_obj_set_style_translate_y((lv_obj_t*)obj, v, 0); }
static void hop_done(lv_anim_t*) { s_hopping = false; }

static void hop(int height) {
  s_hopping = true;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, s_cat);
  lv_anim_set_exec_cb(&a, set_translate_y);
  lv_anim_set_values(&a, 0, -height);
  lv_anim_set_duration(&a, 160);
  lv_anim_set_reverse_duration(&a, 200);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_completed_cb(&a, hop_done);
  lv_anim_start(&a);
}

// Idle "breathing": move one art pixel (2 screen px) up and down.
static void bob_timer(lv_timer_t*) {
  if (s_hopping || game().st.focus.active) return;
  s_bob = s_bob ? 0 : kSpriteScale;
  lv_obj_set_style_translate_y(s_cat, s_bob, 0);
}

static void float_up(void* obj, int32_t v) {
  lv_obj_set_style_translate_y((lv_obj_t*)obj, -v, 0);
  lv_obj_set_style_opa((lv_obj_t*)obj, (lv_opa_t)(255 - v * 255 / 90), 0);
}
static void float_done(lv_anim_t* a) { lv_obj_delete_async((lv_obj_t*)a->var); }

static void spawn_heart() {
  lv_obj_t* h = sprite(s_tile, "icon_heart", 1);
  lv_obj_align(h, LV_ALIGN_CENTER, (std::rand() % 140) - 70, -20 - std::rand() % 40);
  lv_obj_remove_flag(h, LV_OBJ_FLAG_CLICKABLE);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, h);
  lv_anim_set_exec_cb(&a, float_up);
  lv_anim_set_values(&a, 0, 90);
  lv_anim_set_duration(&a, 1100);
  lv_anim_set_completed_cb(&a, float_done);
  lv_anim_start(&a);
}

// ------------------------------------------------------------------ input

static void cat_input(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    s_pet_distance = 0;
  } else if (code == LV_EVENT_PRESSING) {
    lv_point_t v;
    lv_indev_get_vect(lv_indev_active(), &v);
    s_pet_distance += std::abs(v.x) + std::abs(v.y);
    if (s_pet_distance > 140) {  // a stroke across the cat
      s_pet_distance = 0;
      game().pet(now());
      spawn_heart();
      sound("purr");
      react("happy", "icon_heart", 1500);
      after_action();
    }
  } else if (code == LV_EVENT_SHORT_CLICKED) {
    hop(16);
    sound("tap");
  }
}

static void water_tap(lv_event_t*) {
  game().drink(now());
  const pet::DayLog& l = game().day(pet::day_of(now()));
  char buf[48];
  std::snprintf(buf, sizeof buf, "Glass %d of %d", l.glasses(), game().st.water_goal);
  toast_undo(buf, [] { game().undo_drink(now()); });
  after_action();
}

static void vitamin_tap(lv_event_t*) {
  int i = game().take_next_vitamin(now());
  if (i < 0) {
    toast("All vitamins taken today");
  } else {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s taken", game().st.vitamins[i].name.c_str());
    toast_undo(buf, [i] { game().undo_vitamin(i, now()); });
  }
  after_action();
}

static void chip_tap(lv_event_t*) {
  if (s_chip_target >= 0) go_page(s_chip_target);
}

static void icon_tap(lv_event_t*) {
  if (s_icon_name && std::string(s_icon_name) == "icon_scale") go_page(kPageWeighIn);
}

static void status_tap(lv_event_t*) { progress_open(); }

// ------------------------------------------------------------------ build

static lv_obj_t* round_button(lv_obj_t* parent, lv_color_t color, const char* icon, lv_obj_t** text_out) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_size(b, 80, 80);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(b, col::panel(), 0);
  lv_obj_set_style_border_color(b, color, 0);
  lv_obj_set_style_border_width(b, 2, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_bg_color(b, color, LV_STATE_PRESSED);
  lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(b, 2, 0);
  lv_obj_t* img = sprite(b, icon, 1);
  lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
  *text_out = label(b, &lv_font_montserrat_14, col::text(), "");
  return b;
}

void home_create(lv_obj_t* tile) {
  s_tile = tile;
  lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

  // Four arcs around the edge with a gap at the bottom for the page dots.
  const int starts[4] = {115, 195, 275, 355};
  const lv_color_t colors[4] = {col::water(), col::vitamins(), col::activity(), col::tasks()};
  for (int i = 0; i < 4; i++) s_rings[i] = ring(tile, kScreen - 16, 12, starts[i], starts[i] + 70, colors[i]);

  s_time = label(tile, &lv_font_montserrat_48, col::text(), "--:--");
  lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, 40);
  s_date = label(tile, &lv_font_montserrat_16, col::dim(), "");
  lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 96);

  lv_obj_t* disc = backdrop(tile, 260);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, 47);
  s_cat = sprite(tile, "cat_idle_s0", kSpriteScale);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, 30);
  lv_obj_add_flag(s_cat, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(s_cat, LV_OBJ_FLAG_SCROLL_CHAIN);  // strokes pet the cat instead of changing page
  lv_obj_add_event_cb(s_cat, cat_input, LV_EVENT_ALL, nullptr);

  // The chip sits over the empty headroom of the sprite.
  s_chip = button(tile, "", col::tasks(), 220, 30);
  s_chip_label = lv_obj_get_child(s_chip, 0);
  lv_obj_set_style_text_font(s_chip_label, &lv_font_montserrat_14, 0);
  lv_label_set_long_mode(s_chip_label, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_width(s_chip_label, 200);
  lv_obj_align(s_chip, LV_ALIGN_TOP_MID, 0, 124);
  lv_obj_add_event_cb(s_chip, chip_tap, LV_EVENT_CLICKED, nullptr);

  s_icon = sprite(tile, "icon_zz", kSpriteScale);
  lv_obj_align(s_icon, LV_ALIGN_CENTER, 110, -50);
  lv_obj_add_flag(s_icon, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_event_cb(s_icon, icon_tap, LV_EVENT_CLICKED, nullptr);

  s_water_btn = round_button(tile, col::water(), "icon_glass", &s_water_label);
  lv_obj_align(s_water_btn, LV_ALIGN_CENTER, -169, 17);
  lv_obj_add_event_cb(s_water_btn, water_tap, LV_EVENT_CLICKED, nullptr);
  s_vit_btn = round_button(tile, col::vitamins(), "icon_pill", &s_vit_label);
  lv_obj_align(s_vit_btn, LV_ALIGN_CENTER, 169, 17);
  lv_obj_add_event_cb(s_vit_btn, vitamin_tap, LV_EVENT_CLICKED, nullptr);

  s_focus = label(tile, &lv_font_montserrat_20, col::pink(), "");
  lv_obj_align(s_focus, LV_ALIGN_CENTER, 0, 40);
  lv_obj_add_flag(s_focus, LV_OBJ_FLAG_HIDDEN);

  s_status = button(tile, "", col::bg(), 250, 30);
  lv_obj_set_style_border_width(s_status, 0, 0);
  lv_obj_set_style_bg_opa(s_status, LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_font(lv_obj_get_child(s_status, 0), &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(s_status, 0), col::pink(), 0);
  lv_obj_align(s_status, LV_ALIGN_BOTTOM_MID, 0, -40);
  lv_obj_add_event_cb(s_status, status_tap, LV_EVENT_CLICKED, nullptr);

  lv_timer_create(bob_timer, 700, nullptr);
}

// ------------------------------------------------------------------ refresh

static const char* resting_icon(pet::Mood m) {
  pet::Game& g = game();
  pet::Time t = now();
  if (g.st.alarm.ringing) return "icon_alarm";
  if (m == pet::Mood::Sleep) return "icon_zz";
  if (m == pet::Mood::Sick) return "icon_thermo";
  if (g.weight(t).weigh_in_due) return "icon_scale";
  return nullptr;
}

static const char* const kWeekdays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char* const kLifeStages[] = {"Kitten", "Young cat", "Adult", "Wise elder"};

static void refresh_chip(pet::Game& g, pet::Time t) {
  if (g.st.activity.active) {
    int e = g.activity_elapsed(t);
    bool paused = !g.activity_running();
    set_text(s_chip_label, "%s %s  %02d:%02d", paused ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY,
             pet::kActivityTypes[g.st.activity.type], e / 60, e % 60);
    lv_obj_set_style_border_color(s_chip, col::activity(), 0);
    s_chip_target = kPageActivity;
    show(s_chip, true);
    return;
  }
  if (const pet::Task* task = g.next_task(t)) {
    if (task->due_minute >= 0) set_text(s_chip_label, "Next: %s  %s", task->title.c_str(), clock_text(task->due_minute));
    else set_text(s_chip_label, "Next: %s", task->title.c_str());
    lv_obj_set_style_border_color(s_chip, col::tasks(), 0);
    s_chip_target = kPageTasks;
    show(s_chip, true);
    return;
  }
  s_chip_target = -1;
  show(s_chip, false);
}

static void refresh_buttons(pet::Game& g, pet::Time t) {
  const pet::DayLog& l = g.day(pet::day_of(t));
  set_text(s_water_label, "%d/%d", l.glasses(), g.st.water_goal);
  bool water_done = l.glasses() >= g.st.water_goal;
  lv_obj_set_style_bg_color(s_water_btn, water_done ? lv_color_mix(col::water(), col::panel(), 70) : col::panel(), 0);

  int next = g.next_vitamin(t);
  bool due = g.vitamin_due(t);
  if (next < 0) {
    set_text(s_vit_label, LV_SYMBOL_OK);
    button_fill(s_vit_btn, lv_color_mix(col::vitamins(), col::panel(), 70), col::text());
  } else if (due) {
    set_text(s_vit_label, "DUE");
    button_fill(s_vit_btn, col::vitamins(), col::ink());
  } else {
    set_text(s_vit_label, "%s", clock_text(g.st.vitamins[next].minute));
    button_fill(s_vit_btn, col::panel(), col::text());
  }
}

void home_refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  int d = pet::day_of(t);
  const pet::DayLog& l = g.day(d);

  int m = pet::minute_of_day(t);
  set_text(s_time, "%s", clock_text(m));
  int y, mo, dd;
  pet::date_of(t, y, mo, dd);
  set_text(s_date, "%s %d %s", kWeekdays[pet::weekday_of_day((int)(t / pet::kDay))], dd, kMonths[mo - 1]);

  auto tasks = g.tasks_today(t);
  int tasks_done = 0;
  for (auto* task : tasks) tasks_done += task->done_day == d;
  int vits = (int)g.st.vitamins.size();
  int pct[4] = {
      100 * l.glasses() / g.st.water_goal,
      vits ? 100 * g.vitamins_taken(t) / vits : 100,
      100 * g.active_minutes_today(t) / g.st.activity_goal,
      tasks.empty() ? 0 : 100 * tasks_done / (int)tasks.size(),
  };
  for (int i = 0; i < 4; i++) lv_arc_set_value(s_rings[i], pct[i] > 100 ? 100 : pct[i]);

  lv_obj_t* status_label = lv_obj_get_child(s_status, 0);
  set_text(status_label, "%s - Lv %d - %d coin%s  " LV_SYMBOL_RIGHT, kLifeStages[(int)g.life_stage(t)], g.st.level,
           g.st.coins, g.st.coins == 1 ? "" : "s");
  refresh_chip(g, t);
  refresh_buttons(g, t);

  // Focus expedition: the cat is away.
  if (g.st.focus.active) {
    show(s_cat, false);
    show(s_icon, false);
    show(s_focus, true);
    int left = (int)(g.st.focus.end - t);
    if (left < 0) left = 0;
    set_text(s_focus, "Out on an\nexpedition\n\n%02d:%02d\n\nPick me up to\ncall the cat home", left / 60,
             left % 60);
    return;
  }
  show(s_cat, true);
  show(s_focus, false);

  pet::Mood mood = g.mood(t);
  const char* mood_str = mood_name(mood);
  const char* icon = resting_icon(mood);
  if (s_react_mood && lv_tick_get() < s_react_until) {
    mood_str = s_react_mood;
    icon = s_react_icon;
  } else {
    s_react_mood = nullptr;
  }

  char name[32];
  std::snprintf(name, sizeof name, "cat_%s_s%d", mood_str, g.st.shown_stage);
  set_sprite(s_cat, name);
  s_icon_name = icon;
  if (icon) {
    set_sprite(s_icon, icon);
    bool tappable = std::string(icon) == "icon_scale";
    if (tappable) lv_obj_add_flag(s_icon, LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_remove_flag(s_icon, LV_OBJ_FLAG_CLICKABLE);
    show(s_icon, true);
  } else {
    show(s_icon, false);
  }
}

// ------------------------------------------------------------------ reactions

void home_event(const pet::Event& e) {
  using pet::EventType;
  switch (e.type) {
    case EventType::Drank: react("happy", "icon_glass", 2200); hop(12); break;
    case EventType::PillTaken: react("happy", "icon_pill", 2200); hop(12); break;
    case EventType::ActivityLogged: react("happy", "icon_sparkle", 3000); hop(20); break;
    case EventType::TaskDone: react("happy", "icon_check", 2200); hop(16); break;
    case EventType::WeightLogged: react("happy", "icon_scale", 2200); break;
    case EventType::Played: react("happy", "icon_heart", 2000); hop(24); spawn_heart(); break;
    case EventType::LevelUp:
    case EventType::QuestDone:
    case EventType::PerfectDay:
    case EventType::WeightMilestone:
    case EventType::NewBestShape:
    case EventType::StageChanged:
    case EventType::PlanWeekMet:
    case EventType::BossDefeated:
    case EventType::FocusDone:
      react("happy", "icon_sparkle", 3000);
      hop(24);
      break;
    case EventType::FocusFailed:
    case EventType::ActivityDiscarded: react("sad", nullptr, 2500); break;
    default: break;
  }
}

}  // namespace ui
