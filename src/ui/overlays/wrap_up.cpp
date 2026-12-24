// Evening wrap-up: from 21:00, when the screen wakes (or over Home as 21:00 comes), the cat sums up the day: the
// four daily goals, quests and coins, and the streak flame. If enough goals are met for the streak to grow tonight,
// the flame grows in front of you, and it says what the streak chest will hold (it opens when the day ends). Tap "Good
// night" to dismiss it; until then it comes back each time the screen wakes, up to 04:00. After midnight it is titled
// "Yesterday's recap" in gold, so it is clearly the day just gone. ui.cpp opens it (see present_ceremony); Home's recap
// button opens it again.
#include "ui/page.hpp"

namespace ui {

static const uint32_t kGrowAfterMs = 900; // the flame grows this long after the wrap-up opens

// ============================================================ Widgets
static lv_obj_t* s_title;    // "Today's wrap-up", or "Yesterday's recap" after midnight
static lv_obj_t* s_goals[4]; // water, vitamins, activity, tasks
static lv_obj_t* s_totals;   // "Quests 2/3 - +34 coins"
static lv_obj_t* s_perfect;
static lv_obj_t* s_flame;
static lv_obj_t* s_streak; // the streak's length, beside the flame
static lv_obj_t* s_hint;   // what happens to the streak tonight

// ============================================================ Page state
static bool s_grown = false; // the flame has grown to tonight's streak
static lv_timer_t* s_grow_timer = nullptr;

static void set_scale(void* widget, int32_t scale) {
  lv_obj_set_style_transform_scale((lv_obj_t*)widget, scale, 0);
}

// The flame swells and settles as it grows to tonight's streak.
static void grow(lv_timer_t*) {
  s_grow_timer = nullptr;
  if (!game().day_summary(pet::day_of(now())).streak_day) return;
  s_grown = true;
  sound("quest");
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, s_flame);
  lv_anim_set_exec_cb(&a, set_scale);
  lv_anim_set_values(&a, LV_SCALE_NONE, LV_SCALE_NONE * 3 / 2);
  lv_anim_set_duration(&a, 180);
  lv_anim_set_reverse_duration(&a, 260);
  lv_anim_start(&a);
  update();
}

static void create(lv_obj_t* layer) {
  s_title = label(layer, &lv_font_montserrat_28, colors::pink);
  lv_obj_align(s_title, LV_ALIGN_TOP_MID, 0, 40);

  // The four goals in two rows of two.
  for (int i = 0; i < 4; i++) {
    s_goals[i] = label(layer, &lv_font_montserrat_16, colors::dim);
    lv_obj_align(s_goals[i], LV_ALIGN_TOP_MID, i % 2 ? 85 : -85, 90 + i / 2 * 28);
  }
  s_totals = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_align(s_totals, LV_ALIGN_TOP_MID, 0, 158);
  s_perfect = label(layer, &lv_font_montserrat_16, colors::gold, "Perfect Day!");
  lv_obj_align(s_perfect, LV_ALIGN_TOP_MID, 0, 184);

  s_flame = sprite(layer, "icon_flame_1", kSpriteScale);
  lv_obj_set_style_transform_pivot_x(s_flame, lv_pct(50), 0);
  lv_obj_set_style_transform_pivot_y(s_flame, lv_pct(100), 0); // grows up from its base
  lv_obj_align(s_flame, LV_ALIGN_TOP_MID, -36, 214);
  s_streak = label(layer, &lv_font_montserrat_48, colors::gold);
  lv_obj_align(s_streak, LV_ALIGN_TOP_MID, 40, 222);
  s_hint = label(layer, &lv_font_montserrat_14, colors::pink);
  lv_label_set_long_mode(s_hint, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(s_hint, 300);
  lv_obj_align(s_hint, LV_ALIGN_TOP_MID, 0, 300);

  lv_obj_t* done = button(layer, "Good night", colors::accent, 160, 44);
  lv_obj_align(done, LV_ALIGN_BOTTOM_MID, 0, -40);
  on_click(done, dismiss_evening_recap);
}

static void refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  int today = pet::day_of(t);
  const pet::State& s = g.state;
  pet::DaySummary summary = g.day_summary(today);

  // Past midnight the game day is still running, but on the calendar it is yesterday's.
  bool yesterday = pet::day_minute(t) >= 24 * 60;
  set_text(s_title, "%s", yesterday ? "Yesterday's recap" : "Today's wrap-up");
  set_text_color(s_title, yesterday ? colors::gold : colors::pink);

  // Each goal in its habit colour when met, grey when not.
  std::vector<const pet::Task*> tasks = g.tasks_today(t);
  int tasks_done = 0;
  for (const pet::Task* task : tasks)
    if (task->done_day == today) tasks_done++;
  const bool met[4] = {summary.water, summary.vitamins, summary.activity, summary.tasks};
  const lv_color_t habit_colors[4] = {colors::water, colors::vitamins, colors::activity, colors::tasks};
  const std::string texts[4] = {
      format("Water %d/%d", g.day(today).glasses(), s.water_goal),
      format("Vitamins %d/%d", g.vitamins_taken(t), (int)s.vitamins.size()),
      format("Move %d/%d min", g.active_minutes_today(t), s.activity_goal),
      format("Tasks %d/%d", tasks_done, (int)tasks.size()),
  };
  for (int i = 0; i < 4; i++) {
    set_text(s_goals[i], "%s %s", met[i] ? LV_SYMBOL_OK : "-", texts[i].c_str());
    set_text_color(s_goals[i], met[i] ? habit_colors[i] : colors::dim);
  }
  set_text(s_totals, "Quests %d/%d  -  +%d coin%s%s", summary.quests_done, summary.quests, summary.coins,
           summary.coins == 1 ? "" : "s", yesterday ? "" : " today");
  show(s_perfect, summary.perfect);

  // The flame: today's streak, or tonight's once it has grown.
  int streak = s.streaks.overall + (s_grown ? 1 : 0);
  std::string flame = flame_sprite(streak);
  show(s_flame, !flame.empty());
  if (!flame.empty()) set_sprite(s_flame, flame);
  set_text(s_streak, "%d", streak);
  int needed = pet::balance::kGoalsForStreakDay;
  if (summary.streak_day)
    set_text(s_hint, "%d of 4 goals met: your streak grows to %d tonight, and the streak chest holds %d coins",
             summary.goals_met, s.streaks.overall + 1, g.streak_chest_tonight(t));
  else if (s.streaks.overall > 0 && s.streaks.freezes > 0)
    set_text(s_hint, "Meet %d of 4 goals before bed, or a streak freeze will keep your streak safe", needed);
  else if (s.streaks.overall > 0)
    set_text(s_hint, "Meet %d of 4 goals before bed to keep your streak", needed);
  else
    set_text(s_hint, "Meet %d of 4 goals to start a streak", needed);
}

static void on_open() {
  s_grown = false;
  lv_obj_set_style_transform_scale(s_flame, LV_SCALE_NONE, 0);
  if (s_grow_timer) lv_timer_delete(s_grow_timer);
  s_grow_timer = lv_timer_create(grow, kGrowAfterMs, nullptr);
  lv_timer_set_repeat_count(s_grow_timer, 1);
  sound("quest");
}

static void on_close() {
  if (s_grow_timer) lv_timer_delete(s_grow_timer);
  s_grow_timer = nullptr;
}

const Overlay wrap_up_overlay = {
    .name = "Wrap-up",
    .create = create,
    .refresh = refresh,
    .on_open = on_open,
    .on_close = on_close,
};

} // namespace ui
