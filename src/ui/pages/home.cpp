// Home: the watch face and the main way to use the pet.
//
//   - four progress rings round the edge: water, vitamins, activity, tasks
//   - the clock and date
//   - the cat: stroke it to pet it, tap it to make it hop
//   - water and vitamin buttons on either side: one tap logs a glass or a dose
//   - the streak flame beside the cat (it grows with the overall streak) and three quest pips under the
//     date that fill as today's quests are done; tap either to open Progress
//   - a chip above the cat with the next task or the running activity timer, and a tick button beside a
//     task to complete it from here
//   - a status line at the bottom that opens the Progress overlay
//
// The cat shows its mood (happy, sad, sleepy...) and briefly "reacts" to things you do.
// A reminder left undone makes the cat sad in its own way (thirsty, heavy, unwell, restless), with a
// matching icon, and flashes its button or ring. A task left past its time turns the chip red.
//
// While nobody uses it (the screen is dimmed) Home becomes a calm always-on face against AMOLED burn-in:
// only the cat, its icon and a grey clock that drifts to a new spot every minute.
#include <cstdlib>

#include "ui/page.hpp"

namespace ui {

// Where the clock and date drift to on the always-on face, one spot a minute (x, y offsets in px).
// How long the cat celebrates a finished task (happy, with a tick and a heart).
static const uint32_t kTaskDoneReactionMs = 4000;

static const int kPipSize = 10;

static const int kClockDrift[][2] = {{0, 0}, {-28, 6}, {24, 12}, {-14, 18}, {30, 4}, {-30, 14}, {12, 20}, {-6, 8}};

// ============================================================ Widgets
static lv_obj_t* s_tile;
static lv_obj_t* s_full_face;          // everything hidden on the always-on face: rings, buttons, chip, status
static lv_obj_t* s_rings[4];           // water, vitamins, activity, tasks
static lv_obj_t* s_activity_chevrons;  // chase along the activity ring while a session runs
static const float kChaseSpeed = 0.5f; // the activity ring's chevrons: half the usual speed
static lv_obj_t* s_time;
static lv_obj_t* s_date;
static lv_obj_t* s_chip;      // "Next: Call mum 17:00" or the activity timer
static lv_obj_t* s_chip_done; // the tick beside a task chip: completes that task
static lv_obj_t* s_cat;
static lv_obj_t* s_icon;      // small icon next to the cat: Zz, thermometer, scale, glass...
static lv_obj_t* s_away_text; // shown instead of the cat during a focus expedition
static lv_obj_t* s_status;    // "Kitten - Lv 1 - 3 coins >"
static lv_obj_t* s_flame;     // the streak flame left of the cat
static lv_obj_t* s_streak;    // the streak's length, under the flame
static lv_obj_t* s_pips[3];   // today's quests: filled when done
static lv_obj_t* s_water_button;
static lv_obj_t* s_water_text;
static lv_obj_t* s_vitamin_button;
static lv_obj_t* s_vitamin_text;

// ============================================================ Page state
static const char* s_icon_name = nullptr;  // which icon is showing (the scale and dumbbell are tappable)
static const Page* s_chip_opens = nullptr; // the page the chip opens
static int s_chip_task_id = 0;             // the task the chip shows (0 = none)

// A short "reaction" (a mood and icon) shown instead of the cat's resting mood.
static const char* s_reaction_mood = nullptr;
static const char* s_reaction_icon = nullptr;
static uint32_t s_reaction_until = 0;

static int s_clock_spot = 0; // which kClockDrift spot the clock is at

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

// A round 80 px button with an icon and a short text under it.
static lv_obj_t* round_button(lv_obj_t* parent, lv_color_t color, const char* icon, lv_obj_t** text_out) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_size(b, 80, 80);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(b, colors::panel, 0);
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
  *text_out = label(b, &lv_font_montserrat_14, colors::text, "");
  return b;
}

static void create(lv_obj_t* tile) {
  s_tile = tile;
  s_full_face = container(tile);

  // Four arcs round the edge, with a gap at the bottom for the page dots.
  const int starts[4] = {115, 195, 275, 355};
  const lv_color_t ring_colors[4] = {colors::water, colors::vitamins, colors::activity, colors::tasks};
  for (int i = 0; i < 4; i++)
    s_rings[i] = ring(s_full_face, kScreen - 16, 12, starts[i], starts[i] + 70, ring_colors[i]);
  s_activity_chevrons = ring_chevrons(s_full_face, s_rings[2]);

  s_time = label(tile, &lv_font_montserrat_48, colors::text, "--:--");
  lv_obj_align(s_time, LV_ALIGN_TOP_MID, 0, 40);
  s_date = label(tile, &lv_font_montserrat_16, colors::dim, "");
  lv_obj_align(s_date, LV_ALIGN_TOP_MID, 0, 96);

  // lv_obj_t* disc = backdrop(tile, 260);
  // lv_obj_align(disc, LV_ALIGN_CENTER, 0, 47);
  s_cat = sprite(tile, "cat_idle_s0", kSpriteScale);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, 30);
  lv_obj_add_flag(s_cat, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(s_cat, LV_OBJ_FLAG_SCROLL_CHAIN); // a stroke pets the cat instead of changing page
  on_stroke(s_cat, 140, pet_the_cat);
  on_lv_event(s_cat, LV_EVENT_SHORT_CLICKED, [] {
    hop(16);
    sound("tap");
  });

  // The chip sits over the empty space above the cat's head.
  s_chip = button(s_full_face, "", colors::tasks, 220, 30);
  lv_obj_t* chip_text = button_label(s_chip);
  lv_obj_set_style_text_font(chip_text, &lv_font_montserrat_14, 0);
  lv_label_set_long_mode(chip_text, LV_LABEL_LONG_MODE_DOTS); // "..." if too long
  lv_obj_set_width(chip_text, 200);
  lv_obj_align(s_chip, LV_ALIGN_TOP_MID, 0, 132);
  on_click(s_chip, [] {
    if (s_chip_opens) go_to(*s_chip_opens);
  });
  s_chip_done = button(s_full_face, LV_SYMBOL_OK, colors::tasks, 40, 30);
  button_fill(s_chip_done, colors::tasks, colors::ink);
  lv_obj_align(s_chip_done, LV_ALIGN_TOP_MID, 136, 132); // just right of the chip
  on_click(s_chip_done, complete_chip_task);

  s_icon = sprite(tile, "icon_zz", kSpriteScale);
  lv_obj_align(s_icon, LV_ALIGN_CENTER, 110, -50);
  show(s_icon, false);
  on_click(s_icon, [] {
    if (!s_icon_name) return;
    if (std::string(s_icon_name) == "icon_scale") go_to(weigh_in_page);
    if (std::string(s_icon_name) == "icon_dumbbell") go_to(activity_page);
  });

  // Today's quests as three pips between the date and the chip.
  lv_obj_t* pips = lv_obj_create(s_full_face);
  lv_obj_remove_style_all(pips);
  lv_obj_set_size(pips, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(pips, LV_FLEX_FLOW_ROW);
  lv_obj_set_style_pad_column(pips, 8, 0);
  lv_obj_set_style_pad_all(pips, 4, 0); // a little more to tap
  lv_obj_align(pips, LV_ALIGN_TOP_MID, 0, 112);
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

  // The streak flame, left of the cat (the mood icon is on the right).
  s_flame = sprite(s_full_face, "icon_flame_1", kSpriteScale);
  lv_obj_align(s_flame, LV_ALIGN_CENTER, -110, -58);
  s_streak = label(s_full_face, &lv_font_montserrat_16, colors::gold);
  lv_obj_align(s_streak, LV_ALIGN_CENTER, -110, -18);
  for (lv_obj_t* part : {s_flame, s_streak}) {
    lv_obj_add_flag(part, LV_OBJ_FLAG_CLICKABLE);
    on_click(part, [] { open_overlay(progress_overlay); });
  }

  s_water_button = round_button(s_full_face, colors::water, "icon_glass", &s_water_text);
  lv_obj_align(s_water_button, LV_ALIGN_CENTER, -169, 17);
  on_click(s_water_button, drink);
  s_vitamin_button = round_button(s_full_face, colors::vitamins, "icon_pill", &s_vitamin_text);
  lv_obj_align(s_vitamin_button, LV_ALIGN_CENTER, 169, 17);
  on_click(s_vitamin_button, take_vitamin);

  s_away_text = label(tile, &lv_font_montserrat_20, colors::pink, "");
  lv_obj_align(s_away_text, LV_ALIGN_CENTER, 0, 40);
  show(s_away_text, false);

  s_status = button(s_full_face, "", colors::background, 250, 30);
  lv_obj_set_style_border_width(s_status, 0, 0);
  lv_obj_set_style_bg_opa(s_status, LV_OPA_TRANSP, 0);
  lv_obj_set_style_text_font(button_label(s_status), &lv_font_montserrat_14, 0);
  set_text_color(button_label(s_status), colors::pink);
  lv_obj_align(s_status, LV_ALIGN_BOTTOM_MID, 0, -40);
  on_click(s_status, [] { open_overlay(progress_overlay); });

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
  for (lv_obj_t* text : {s_time, s_date}) {
    lv_obj_set_style_translate_x(text, kClockDrift[spot][0], 0);
    lv_obj_set_style_translate_y(text, kClockDrift[spot][1], 0);
  }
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
    set_border_color(s_chip, colors::activity);
    s_chip_opens = &activity_page;
    s_chip_task_id = 0;
    show(s_chip, true);
  } else if (const pet::Task* task = g.next_task(t)) {
    if (task->due_minute >= 0)
      set_text(chip_text, "Next: %s  %s", task->title.c_str(), clock_text(task->due_minute).c_str());
    else
      set_text(chip_text, "Next: %s", task->title.c_str());
    overdue = g.task_overdue(*task, t);
    set_border_color(s_chip, overdue ? colors::alert : colors::tasks);
    s_chip_opens = &tasks_page;
    s_chip_task_id = task->id;
    show(s_chip, true);
  } else {
    s_chip_opens = nullptr;
    s_chip_task_id = 0;
    show(s_chip, false);
  }
  set_flashing(s_chip, overdue);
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

static void refresh_cat() {
  pet::Game& g = game();
  pet::Time t = now();

  // On a focus expedition the cat is away.
  if (g.state.focus.active) {
    show(s_cat, false);
    show(s_icon, false);
    show(s_away_text, true);
    int left = (int)(g.state.focus.end - t);
    if (left < 0) left = 0;
    set_text(s_away_text, "Out on an\nexpedition\n\n%02d:%02d\n\nPick me up to\ncall the cat home", left / 60,
             left % 60);
    return;
  }
  show(s_cat, true);
  show(s_away_text, false);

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

static void refresh() {
  pet::Game& g = game();
  pet::Time t = now();
  refresh_clock();
  show(s_full_face, !screen_dimmed());
  refresh_rings();
  set_text(button_label(s_status), "%s - Lv %d - %d coin%s  " LV_SYMBOL_RIGHT, pet::life_stage_name(g.life_stage(t)),
           g.state.level, g.state.coins, g.state.coins == 1 ? "" : "s");
  refresh_markers();
  refresh_chip();
  refresh_buttons();
  refresh_cat();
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
    .background = "view_4",
};

} // namespace ui
