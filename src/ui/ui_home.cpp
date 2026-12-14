// Home screen: watch face with the cat in the middle and the daily progress ring.
#include <cstdio>
#include <cstdlib>

#include "core/balance.hpp"
#include "ui/ui.hpp"

namespace ui {

namespace B = pet::balance;

static lv_obj_t* s_tile;
static lv_obj_t* s_rings[4];  // water, vitamins, activity, tasks
static lv_obj_t* s_time;
static lv_obj_t* s_date;
static lv_obj_t* s_status;
static lv_obj_t* s_cat;
static lv_obj_t* s_icon;
static lv_obj_t* s_focus;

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
  lv_obj_align(h, LV_ALIGN_CENTER, (std::rand() % 140) - 70, -40 - std::rand() % 40);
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

// ------------------------------------------------------------------ touch on the cat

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
    if (game().st.alarm.ringing) return;
    hop(16);
    sound("tap");
  }
}

// ------------------------------------------------------------------ build

void home_create(lv_obj_t* tile) {
  s_tile = tile;
  lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

  // Four arcs around the edge with a gap at the bottom for the page dots.
  const int starts[4] = {115, 195, 275, 355};
  const lv_color_t colors[4] = {col::water(), col::vitamins(), col::activity(), col::tasks()};
  for (int i = 0; i < 4; i++) s_rings[i] = ring(tile, kScreen - 16, 12, starts[i], starts[i] + 70, colors[i]);

  s_time = label(tile, &lv_font_montserrat_48, col::text(), "--:--");
  lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, 44);
  s_date = label(tile, &lv_font_montserrat_16, col::dim(), "");
  lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 100);

  lv_obj_t* disc = backdrop(tile, 280);
  lv_obj_align(disc, LV_ALIGN_CENTER, 0, 40);
  s_cat = sprite(tile, "cat_idle_s0", kSpriteScale);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, 14);
  lv_obj_add_flag(s_cat, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(s_cat, LV_OBJ_FLAG_SCROLL_CHAIN);  // strokes pet the cat instead of changing page
  lv_obj_add_event_cb(s_cat, cat_input, LV_EVENT_ALL, nullptr);

  s_icon = sprite(tile, "icon_zz", kSpriteScale);
  lv_obj_align(s_icon, LV_ALIGN_CENTER, 112, -62);
  lv_obj_add_flag(s_icon, LV_OBJ_FLAG_HIDDEN);

  s_focus = label(tile, &lv_font_montserrat_20, col::pink(), "");
  lv_obj_align(s_focus, LV_ALIGN_CENTER, 0, 40);
  lv_obj_add_flag(s_focus, LV_OBJ_FLAG_HIDDEN);

  s_status = label(tile, &lv_font_montserrat_16, col::pink(), "");
  lv_obj_align(s_status, LV_ALIGN_BOTTOM_MID, 0, -42);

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
  const pet::DayLog& l = g.day(pet::day_of(t));
  int dm = pet::day_minute(t);
  for (size_t i = 0; i < g.st.vitamins.size(); i++)
    if (dm >= g.st.vitamins[i].minute && (i >= l.vit_minutes.size() || l.vit_minutes[i] < 0)) return "icon_pill";
  return nullptr;
}

static const char* const kWeekdays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
static const char* const kLifeStages[] = {"Kitten", "Young cat", "Adult", "Wise elder"};

void home_refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  int d = pet::day_of(t);
  const pet::DayLog& l = g.day(d);

  int m = pet::minute_of_day(t);
  set_text(s_time, "%02d:%02d", m / 60, m % 60);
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
      100 * l.active_minutes / g.st.activity_goal,
      tasks.empty() ? 0 : 100 * tasks_done / (int)tasks.size(),
  };
  for (int i = 0; i < 4; i++) lv_arc_set_value(s_rings[i], pct[i] > 100 ? 100 : pct[i]);

  set_text(s_status, "%s  -  Lv %d  -  %d coin%s", kLifeStages[(int)g.life_stage(t)], g.st.level, g.st.coins,
           g.st.coins == 1 ? "" : "s");

  // Focus expedition: the cat is away.
  if (g.st.focus.active) {
    lv_obj_add_flag(s_cat, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(s_focus, LV_OBJ_FLAG_HIDDEN);
    int left = (int)(g.st.focus.end - t);
    if (left < 0) left = 0;
    set_text(s_focus, "Out on an expedition\n\n%02d:%02d\n\nPick me up to\ncall the cat home", left / 60, left % 60);
    return;
  }
  lv_obj_remove_flag(s_cat, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(s_focus, LV_OBJ_FLAG_HIDDEN);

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
  if (icon) {
    set_sprite(s_icon, icon);
    lv_obj_remove_flag(s_icon, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(s_icon, LV_OBJ_FLAG_HIDDEN);
  }
}

// ------------------------------------------------------------------ reactions

void home_event(const pet::Event& e) {
  using pet::EventType;
  switch (e.type) {
    case EventType::Drank: react("happy", "icon_glass", 2200); hop(12); break;
    case EventType::PillTaken: react("happy", "icon_pill", 2200); hop(12); break;
    case EventType::ActivityLogged: react("active", "icon_dumbbell", 3000); hop(20); break;
    case EventType::TaskDone: react("happy", "icon_check", 2200); hop(16); break;
    case EventType::WeightLogged: react("happy", "icon_scale", 2200); break;
    case EventType::Played: react("happy", "icon_heart", 2000); hop(24); spawn_heart(); break;
    case EventType::LevelUp:
    case EventType::QuestDone:
    case EventType::PerfectDay:
    case EventType::WeightMilestone:
    case EventType::NewBestShape:
    case EventType::StageChanged:
    case EventType::BossDefeated:
    case EventType::FocusDone:
      react("happy", "icon_sparkle", 3000);
      hop(24);
      break;
    case EventType::FocusFailed: react("sad", nullptr, 2500); break;
    default: break;
  }
}

}  // namespace ui
