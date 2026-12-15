// Progress (opened from the status line on Home): level and XP (and what the next level unlocks in the shop),
// coins and streak, today's goals, the daily quests, the weekly boss and your bond with the cat.
// The Shop button goes to the Shop page. Tap anywhere else to close; it also closes by itself after 15 seconds.
#include <algorithm>

#include "ui/page.hpp"

namespace ui {

// ============================================================ Widgets
static lv_obj_t* s_level;
static lv_obj_t* s_xp_bar;
static lv_obj_t* s_xp;
static lv_obj_t* s_summary; // coins, streak, freezes
static lv_obj_t* s_today;   // today's four goals
static lv_obj_t* s_quests[3];
static lv_obj_t* s_boss;
static lv_obj_t* s_boss_picture; // more battered as its HP drops
static lv_obj_t* s_boss_bar;
static lv_obj_t* s_bond;

static void create(lv_obj_t* layer) {
  on_click(layer, [] { close_overlay(progress_overlay); });

  s_level = label(layer, &lv_font_montserrat_28, colors::gold);
  lv_obj_align(s_level, LV_ALIGN_TOP_MID, 0, 36);
  s_xp_bar = bar(layer, 240, 12, colors::gold);
  lv_obj_align(s_xp_bar, LV_ALIGN_TOP_MID, 0, 76);
  s_xp = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_xp, LV_ALIGN_TOP_MID, 0, 92);
  s_summary = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_align(s_summary, LV_ALIGN_TOP_MID, 0, 114);
  s_today = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_today, LV_ALIGN_TOP_MID, 0, 138);

  lv_obj_t* quests_heading = label(layer, &lv_font_montserrat_16, colors::pink, "Daily quests");
  lv_obj_align(quests_heading, LV_ALIGN_TOP_MID, 0, 166);
  for (int i = 0; i < 3; i++) {
    s_quests[i] = label(layer, &lv_font_montserrat_16, colors::text);
    lv_obj_align(s_quests[i], LV_ALIGN_TOP_MID, 0, 190 + i * 24);
  }

  lv_obj_t* disc = backdrop(layer, 84);
  lv_obj_align(disc, LV_ALIGN_TOP_LEFT, 88, 268);
  s_boss_picture = sprite(layer, "boss_blob", 2);
  lv_obj_align(s_boss_picture, LV_ALIGN_TOP_LEFT, 98, 278);
  s_boss = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_set_style_text_align(s_boss, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(s_boss, LV_ALIGN_TOP_LEFT, 190, 268);
  s_boss_bar = bar(layer, 170, 12, colors::alert);
  lv_obj_align(s_boss_bar, LV_ALIGN_TOP_LEFT, 190, 336);

  s_bond = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_bond, LV_ALIGN_TOP_MID, 0, 364);
  lv_obj_t* shop = button(layer, "Shop", colors::gold, 120, 34);
  lv_obj_align(shop, LV_ALIGN_TOP_MID, 0, 386);
  on_click(shop, [] { go_to(shop_page); });
}

static const char* plural(int n) {
  return n == 1 ? "" : "s";
}

static void refresh() {
  pet::Game& g = game();
  const pet::State& s = g.state;
  pet::Time t = now();
  int today = pet::day_of(t);

  set_text(s_level, "Level %d", s.level);
  lv_bar_set_value(s_xp_bar, 100 * s.xp / std::max(1, g.xp_for_next_level()), LV_ANIM_OFF);
  int next = g.next_unlock();
  if (next >= 0)
    set_text(s_xp, "%d / %d XP  -  Lv %d: %s", s.xp, g.xp_for_next_level(), g.item_level(next),
             pet::kRoomItems[next].name);
  else
    set_text(s_xp, "%d / %d XP", s.xp, g.xp_for_next_level());
  set_text(s_summary, "%d coin%s  -  streak %d  -  %d freeze%s", s.coins, plural(s.coins), s.streaks.overall,
           s.streaks.freezes, plural(s.streaks.freezes));

  std::vector<const pet::Task*> tasks = g.tasks_today(t);
  int tasks_done = 0;
  for (const pet::Task* task : tasks)
    if (task->done_day == today) tasks_done++;
  set_text(s_today, "Today: %d/%d water  -  %d/%d pills  -  %d/%d min  -  %d/%d tasks", g.day(today).glasses(),
           s.water_goal, g.vitamins_taken(t), (int)s.vitamins.size(), g.active_minutes_today(t), s.activity_goal,
           tasks_done, (int)tasks.size());

  std::vector<pet::Quest> quests = g.quests(t);
  for (int i = 0; i < 3; i++) {
    if (i >= (int)quests.size()) {
      set_text(s_quests[i], "");
      continue;
    }
    set_text(s_quests[i], "%s %s", quests[i].done ? LV_SYMBOL_OK : "-", quests[i].text);
    set_text_color(s_quests[i], quests[i].done ? colors::vitamins : colors::text);
  }

  const pet::Boss& boss = s.boss;
  set_sprite(s_boss_picture, boss_sprite(boss.hp, boss.max_hp));
  lv_obj_set_size(s_boss_picture, LV_SIZE_CONTENT, LV_SIZE_CONTENT); // the pictures differ a little in size
  if (boss.hp > 0)
    set_text(s_boss, "Weekly boss\n%s\n%d / %d HP", pet::boss_name(boss.week), boss.hp, boss.max_hp);
  else
    set_text(s_boss, "Weekly boss\n%s\nDefeated!", pet::boss_name(boss.week));
  lv_bar_set_value(s_boss_bar, boss.max_hp ? 100 * boss.hp / boss.max_hp : 0, LV_ANIM_OFF);

  set_text(s_bond, "%s  -  bond level %d  -  best streak %d", pet::life_stage_name(g.life_stage(t)), g.bond_level(),
           s.streaks.best_overall);
}

const Overlay progress_overlay = {
    .name = "Progress",
    .create = create,
    .refresh = refresh,
    .on_open = [] { sound("tap"); },
    .auto_close_ms = 15000,
};

} // namespace ui
