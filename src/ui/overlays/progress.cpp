// Progress (opened from the status line on Home): level and XP (and what the next level unlocks in the shop),
// coins and streak, today's goals, the daily quests, the week's challenge, the weekly boss and its tier, and your
// bond with the cat. The Shop button goes to the Shop page, Trophies opens the trophy cabinet, Season the season track.
// Tap a quest not done yet, or the challenge, to swap it for another (a reroll, for coins, with Undo). Tap anywhere
// else to close; it also closes by itself after 15 seconds.
#include <algorithm>

#include "ui/page.hpp"

namespace ui {

// ============================================================ Widgets
static lv_obj_t* s_level;
static lv_obj_t* s_xp_bar;
static lv_obj_t* s_xp;
static lv_obj_t* s_summary;        // coins, streak, freezes
static lv_obj_t* s_today;          // today's four goals
static lv_obj_t* s_quests_heading; // "Daily quests", and what a swap costs
static lv_obj_t* s_quests[pet::kQuestSlots];
static lv_obj_t* s_challenge; // the week's challenge and how far it has got
static lv_obj_t* s_boss;
static lv_obj_t* s_boss_picture; // more battered as its HP drops
static lv_obj_t* s_boss_bar;
static lv_obj_t* s_bond;

// A tap on a quest: swap it for another, for coins (features/shop_extras.cpp).
static void swap_quest(int slot) {
  pet::Game& g = game();
  pet::Time t = now();
  std::vector<pet::Quest> quests = g.quests(t);
  if (slot >= (int)quests.size()) return;
  int price = g.reroll_price(t);
  if (quests[slot].done) {
    toast("Done already - it stays");
  } else if (g.reroll_quest(slot, t)) {
    toast_undo(format("Swapped for: %s (%d coins)", g.quests(t)[slot].text, price),
               [slot] { game().undo_reroll(slot, now()); });
  } else if (g.level() < pet::balance::kRerollLevel) {
    toast(format("Swapping quests unlocks at level %d", pet::balance::kRerollLevel));
  } else if (price == 0) {
    toast("No more swaps today");
  } else if (g.state.wallet.coins < price) {
    toast(format("%d more coins needed", price - g.state.wallet.coins));
  } else {
    toast("No other quest to swap it for");
  }
}

// A tap on the challenge: swap it for another, once a week (features/challenge.cpp).
static void swap_challenge() {
  pet::Game& g = game();
  pet::Time t = now();
  int price = g.challenge_reroll_price(t);
  pet::WeeklyChallenge c = g.challenge(t);
  if (c.done) {
    toast("Done already - well done!");
  } else if (g.reroll_challenge(t)) {
    toast_undo(format("This week: %s (%d coins)", g.challenge(t).text.c_str(), price),
               [] { game().undo_reroll_challenge(now()); });
  } else if (g.level() < pet::balance::kRerollLevel) {
    toast(format("Swapping unlocks at level %d", pet::balance::kRerollLevel));
  } else if (price == 0) {
    toast("One swap a week - used");
  } else if (g.state.wallet.coins < price) {
    toast(format("%d more coins needed", price - g.state.wallet.coins));
  } else {
    toast("No other challenge to swap it for");
  }
}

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

  s_quests_heading = label(layer, &lv_font_montserrat_16, colors::pink, "Daily quests");
  lv_obj_align(s_quests_heading, LV_ALIGN_TOP_MID, 0, 166);
  for (int i = 0; i < pet::kQuestSlots; i++) {
    s_quests[i] = label(layer, &lv_font_montserrat_16, colors::text);
    lv_obj_align(s_quests[i], LV_ALIGN_TOP_MID, 0, 190 + i * 24);
    lv_obj_add_flag(s_quests[i], LV_OBJ_FLAG_CLICKABLE);
    on_click(s_quests[i], [i] { swap_quest(i); });
  }

  s_challenge = label(layer, &lv_font_montserrat_14, colors::pink);
  lv_obj_align(s_challenge, LV_ALIGN_TOP_MID, 0, 264);
  lv_obj_add_flag(s_challenge, LV_OBJ_FLAG_CLICKABLE);
  on_click(s_challenge, swap_challenge);

  lv_obj_t* disc = backdrop(layer, 84);
  lv_obj_align(disc, LV_ALIGN_TOP_LEFT, 88, 288);
  s_boss_picture = sprite(layer, "boss_blob", 2);
  lv_obj_align(s_boss_picture, LV_ALIGN_TOP_LEFT, 98, 298);
  s_boss = label(layer, &lv_font_montserrat_16, colors::text);
  lv_obj_set_style_text_align(s_boss, LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_align(s_boss, LV_ALIGN_TOP_LEFT, 190, 288);
  s_boss_bar = bar(layer, 170, 12, colors::alert);
  lv_obj_align(s_boss_bar, LV_ALIGN_TOP_LEFT, 190, 356);

  s_bond = label(layer, &lv_font_montserrat_14, colors::dim);
  lv_obj_align(s_bond, LV_ALIGN_TOP_MID, 0, 380);
  lv_obj_t* shop = button(layer, "Shop", colors::gold, 82, 34);
  lv_obj_align(shop, LV_ALIGN_TOP_MID, -88, 398);
  on_click(shop, [] { go_to(shop_page); });
  lv_obj_t* trophies = button(layer, "Trophies", colors::gold, 86, 34);
  lv_obj_align(trophies, LV_ALIGN_TOP_MID, 0, 398);
  on_click(trophies, [] {
    close_overlay(progress_overlay);
    open_overlay(trophies_overlay);
  });
  lv_obj_t* season = button(layer, "Season", colors::gold, 82, 34);
  lv_obj_align(season, LV_ALIGN_TOP_MID, 88, 398);
  on_click(season, [] {
    close_overlay(progress_overlay);
    open_overlay(season_overlay);
  });
}

static const char* plural(int n) {
  return n == 1 ? "" : "s";
}

static void refresh() {
  pet::Game& g = game();
  const pet::State& s = g.state;
  pet::Time t = now();
  int today = pet::day_of(t);

  set_text(s_level, "Level %d", g.level());
  lv_bar_set_value(s_xp_bar, 100 * g.xp_in_level() / std::max(1, g.xp_for_next_level()), LV_ANIM_OFF);
  int next = g.next_unlock();
  if (next >= 0)
    set_text(s_xp, "%d / %d XP  -  Lv %d: %s", g.xp_in_level(), g.xp_for_next_level(), g.item_level(next),
             pet::kCatalog[next].name);
  else
    set_text(s_xp, "%d / %d XP", g.xp_in_level(), g.xp_for_next_level());
  set_text(s_summary, "%d coin%s  -  %d star%s  -  streak %d  -  %d freeze%s", s.wallet.coins, plural(s.wallet.coins),
           s.wallet.stars, plural(s.wallet.stars), s.streaks.overall, s.streaks.freezes, plural(s.streaks.freezes));

  std::vector<const pet::Task*> tasks = g.tasks_today(t);
  int tasks_done = 0;
  for (const pet::Task* task : tasks)
    if (task->done_day == today) tasks_done++;
  set_text(s_today, "Today: %d/%d water  -  %d/%d pills  -  %d/%d min  -  %d/%d tasks", g.day(today).glasses(),
           s.water_goal, g.vitamins_taken(t), (int)s.vitamins.size(), g.active_minutes_today(t), s.activity_goal,
           tasks_done, (int)tasks.size());

  std::vector<pet::Quest> quests = g.quests(t);
  int swap = g.reroll_price(t);
  if (g.away(today))
    set_text(s_quests_heading, "Away - no quests");
  else if (swap > 0)
    set_text(s_quests_heading, "Daily quests - tap one to swap (%d)", swap);
  else
    set_text(s_quests_heading, "Daily quests");
  for (int i = 0; i < pet::kQuestSlots; i++) {
    if (i >= (int)quests.size()) {
      set_text(s_quests[i], "");
      continue;
    }
    bool hard = quests[i].tier == 2; // the hard one pays a star
    set_text(s_quests[i], "%s %s%s", quests[i].done ? LV_SYMBOL_OK : "-", quests[i].text, hard ? " (+1 star)" : "");
    set_text_color(s_quests[i], quests[i].done ? colors::vitamins : hard ? colors::gold : colors::text);
  }

  pet::WeeklyChallenge c = g.challenge(t);
  if (c.done)
    set_text(s_challenge, "%s This week: %s", LV_SYMBOL_OK, c.text.c_str());
  else
    set_text(s_challenge, "This week: %s (%d/%d)", c.text.c_str(), c.progress, c.goal);
  set_text_color(s_challenge, c.done ? colors::vitamins : colors::pink);

  const pet::Boss& boss = s.boss;
  set_sprite(s_boss_picture, boss_sprite(boss.week, boss.hp, boss.max_hp));
  lv_obj_set_size(s_boss_picture, LV_SIZE_CONTENT, LV_SIZE_CONTENT); // the pictures differ a little in size
  if (boss.hp > 0)
    set_text(s_boss, "Weekly boss - tier %d\n%s\n%d / %d HP", boss.tier, pet::boss_name(boss.week), boss.hp,
             boss.max_hp);
  else
    set_text(s_boss, "Weekly boss - tier %d\n%s\nDefeated!", boss.tier, pet::boss_name(boss.week));
  lv_bar_set_value(s_boss_bar, boss.max_hp ? 100 * boss.hp / boss.max_hp : 0, LV_ANIM_OFF);

  // The cat's personality before its age: "Athletic adult" (features/traits.cpp).
  std::string stage = pet::life_stage_name(g.life_stage(t));
  pet::Trait trait = g.main_trait();
  if (trait != pet::Trait::None) {
    std::string name = pet::trait_name(trait);
    stage = format("%c%s %c%s", name[0] - 32, name.c_str() + 1, stage[0] + 32, stage.c_str() + 1);
  }
  set_text(s_bond, "%s  -  bond level %d  -  best streak %d", stage.c_str(), g.bond_level(), s.streaks.best_overall);
}

const Overlay progress_overlay = {
    .name = "Progress",
    .create = create,
    .refresh = refresh,
    .on_open = [] { sound("tap"); },
    .auto_close_ms = 15000,
};

} // namespace ui
