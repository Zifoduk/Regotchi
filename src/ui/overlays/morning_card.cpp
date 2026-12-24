// Morning card: the first time the screen wakes each morning, the cat presents today's three quests (an easy, a
// medium and a hard one), with the streak to keep going, and on Mondays the week's challenge. Tap "Let's go" to accept
// them and close it. ui.cpp opens it (see present_ceremony).
#include "ui/page.hpp"

namespace ui {

static const int kPipSize = 12;

// ============================================================ Widgets
static lv_obj_t* s_subtitle; // "Today's quests...", on Mondays the week's challenge, after days away the rest
static lv_obj_t* s_cat;
static lv_obj_t* s_pips[3];
static lv_obj_t* s_quests[3];
static lv_obj_t* s_flame;
static lv_obj_t* s_streak;

static void create(lv_obj_t* layer) {
  lv_obj_t* title = label(layer, &lv_font_montserrat_28, colors::pink, "Good morning!");
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 34);
  s_subtitle = label(layer, &lv_font_montserrat_14, colors::dim, "");
  lv_obj_align(s_subtitle, LV_ALIGN_TOP_MID, 0, 74);

  s_cat = sprite(layer, "cat_happy_s0", 1);
  lv_obj_align(s_cat, LV_ALIGN_TOP_MID, 0, 94);

  // The card the cat holds up: one row per quest, a pip and its words.
  lv_obj_t* card = lv_obj_create(layer);
  lv_obj_remove_style_all(card);
  lv_obj_set_size(card, 340, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_color(card, colors::panel, 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(card, colors::gold, 0);
  lv_obj_set_style_border_width(card, 2, 0);
  lv_obj_set_style_radius(card, 16, 0);
  lv_obj_set_style_pad_hor(card, 18, 0);
  lv_obj_set_style_pad_ver(card, 12, 0);
  lv_obj_set_style_pad_row(card, 8, 0);
  lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
  lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 224);
  for (int i = 0; i < 3; i++) {
    lv_obj_t* row = lv_obj_create(card);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 10, 0);
    s_pips[i] = lv_obj_create(row);
    lv_obj_remove_style_all(s_pips[i]);
    lv_obj_set_size(s_pips[i], kPipSize, kPipSize);
    lv_obj_set_style_radius(s_pips[i], LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_pips[i], 2, 0);
    lv_obj_set_style_border_color(s_pips[i], colors::gold, 0);
    lv_obj_set_style_bg_color(s_pips[i], colors::gold, 0);
    s_quests[i] = label(row, &lv_font_montserrat_16, colors::text);
  }

  s_flame = sprite(layer, "icon_flame_1", 1);
  lv_obj_align(s_flame, LV_ALIGN_TOP_MID, -110, 344);
  s_streak = label(layer, &lv_font_montserrat_14, colors::gold);
  lv_obj_align(s_streak, LV_ALIGN_TOP_MID, 8, 352);

  lv_obj_t* go = button(layer, "Let's go!", colors::gold, 150, 44);
  button_fill(go, colors::gold, colors::ink);
  lv_obj_align(go, LV_ALIGN_BOTTOM_MID, 0, -34);
  on_click(go, [] { close_overlay(morning_card_overlay); });
}

static void refresh() {
  pet::Game& g = game();
  set_sprite(s_cat, cat_sprite("happy", g.state.shown_stage));
  dress_cat(s_cat, g);

  std::vector<pet::Quest> quests = g.quests(now());
  for (int i = 0; i < 3; i++) {
    bool listed = i < (int)quests.size();
    show(lv_obj_get_parent(s_pips[i]), listed);
    if (!listed) continue;
    set_bg_opa(s_pips[i], quests[i].done ? LV_OPA_COVER : LV_OPA_TRANSP);
    bool hard = quests[i].tier == 2; // the hard one pays a star
    set_text(s_quests[i], "%s", quests[i].text);
    set_text_color(s_quests[i], hard ? colors::gold : colors::text);
  }
  // Back after days away, the cat says how rested it is (features/welcome_back.cpp); on Mondays it also brings the
  // week's challenge.
  int today = pet::day_of(now());
  bool monday = pet::weekday_of_day(today) == 0;
  int rested = g.rested_xp_left(today);
  if (rested > 0)
    set_text(s_subtitle, "Welcome back! Rested: +%d bonus XP today", rested);
  else if (monday)
    set_text(s_subtitle, "This week: %s", g.challenge(now()).text.c_str());
  else
    set_text(s_subtitle, "Today's quests - the gold one pays a star");
  set_text_color(s_subtitle, rested > 0 ? colors::vitamins : monday ? colors::pink : colors::dim);

  int streak = g.state.streaks.overall;
  std::string flame = flame_sprite(streak);
  show(s_flame, !flame.empty());
  if (!flame.empty()) set_sprite(s_flame, flame);
  if (streak > 0)
    set_text(s_streak, "%d-day streak - keep it going", streak);
  else
    set_text(s_streak, "%d of 4 goals today starts a streak", pet::balance::kGoalsForStreakDay);
}

const Overlay morning_card_overlay = {
    .name = "Morning card",
    .create = create,
    .refresh = refresh,
    .on_open = [] { sound("quest"); },
};

} // namespace ui
