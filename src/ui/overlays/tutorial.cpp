// Tutorial: a few cards that show a new user the basics: the cat, logging, moving around, goals, rewards, the Guide.
// ui.cpp opens it over Home for a new cat until it is finished or skipped; the Guide's last row plays it again.
#include <algorithm>
#include <string>
#include <vector>

#include "ui/page.hpp"

namespace ui {

namespace balance = pet::balance;

static const int kMaxPictures = 4;
static const int kDotSize = 8;

struct Step {
  const char* heading;
  std::string text;
  std::vector<const char*> pictures; // sprites side by side; none = the cat
};

static const std::vector<Step>& steps() {
  static const std::vector<Step> kSteps = {
      {"Meet your cat", "It feels the way you live.\nLook after yourself, and it stays happy and healthy", {}},
      {"Log with one tap",
       "Under the cat are two buttons.\nTap the glass each time you drink, and the pill when you take your vitamins",
       {"icon_glass", "icon_pill"}},
      {"Moving around",
       "Swipe sideways for more pages.\nOn Home, swipe up for the Shop, or pull down to see how the cat feels",
       {"icon_scale", "icon_dumbbell", "icon_check", "icon_alarm"}},
      {"Four goals a day",
       format("Water, vitamins, activity and tasks each fill a ring round the screen.\n"
              "Meet %d of the 4 every day to grow your streak",
              balance::kGoalsForStreakDay),
       {"icon_flame_3"}},
      {"Good habits pay",
       "Everything you do earns XP and coins, and hits the boss of the week.\nSpend the coins on your cat in the Shop",
       {"icon_coin", "boss_blob", "icon_gift"}},
      {"That's all you need",
       "Want to know more later?\nOpen Settings, the last page on the right, and tap Guide",
       {"icon_heart"}},
  };
  return kSteps;
}

// ============================================================ Widgets
static lv_obj_t* s_heading;
static lv_obj_t* s_cat;
static lv_obj_t* s_picture_row;
static lv_obj_t* s_pictures[kMaxPictures];
static lv_obj_t* s_text;
static std::vector<lv_obj_t*> s_dots; // one per step
static lv_obj_t* s_back;
static lv_obj_t* s_next;
static lv_obj_t* s_skip;

// ============================================================ Page state
static int s_step = 0; // kept while it is closed, so it goes on where it was left

static bool last_step() {
  return s_step == (int)steps().size() - 1;
}

static void finish() {
  s_step = 0;
  game().finish_tutorial();
  close_overlay(tutorial_overlay);
}

static void next() {
  if (last_step())
    finish();
  else
    s_step++;
}

// A see-through box that sets its children side by side.
static lv_obj_t* row(lv_obj_t* layer, int gap) {
  lv_obj_t* box = lv_obj_create(layer);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(box, gap, 0);
  return box;
}

static void create(lv_obj_t* layer) {
  s_heading = label(layer, &lv_font_montserrat_28, colors::pink);
  lv_obj_align(s_heading, LV_ALIGN_TOP_MID, 0, 48);

  s_cat = sprite(layer, "cat_happy_s0", 1);
  lv_obj_align(s_cat, LV_ALIGN_CENTER, 0, -80);
  s_picture_row = row(layer, 14);
  for (lv_obj_t*& picture : s_pictures) picture = sprite(s_picture_row, "", 2);
  lv_obj_align(s_picture_row, LV_ALIGN_CENTER, 0, -80);

  s_text = label(layer, &lv_font_montserrat_20, colors::text);
  lv_label_set_long_mode(s_text, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_width(s_text, 380);
  lv_obj_set_style_text_align(s_text, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_line_space(s_text, 4, 0);
  lv_obj_align(s_text, LV_ALIGN_TOP_MID, 0, 222);

  lv_obj_t* dots = row(layer, kDotSize);
  for (size_t i = 0; i < steps().size(); i++) {
    lv_obj_t* dot = lv_obj_create(dots);
    lv_obj_remove_style_all(dot);
    lv_obj_set_size(dot, kDotSize, kDotSize);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    s_dots.push_back(dot);
  }
  lv_obj_align(dots, LV_ALIGN_TOP_MID, 0, 352);

  lv_obj_t* buttons = row(layer, 12); // Next moves to the middle while Back is hidden
  s_back = button(buttons, "Back", colors::pink, 100, 44);
  on_click(s_back, [] { s_step = std::max(0, s_step - 1); });
  s_next = button(buttons, "", colors::gold, 130, 44);
  button_fill(s_next, colors::gold, colors::ink);
  on_click(s_next, next);
  lv_obj_align(buttons, LV_ALIGN_TOP_MID, 0, 372);

  s_skip = label(layer, &lv_font_montserrat_16, colors::dim, "Skip");
  lv_obj_align(s_skip, LV_ALIGN_TOP_MID, 0, 428);
  lv_obj_add_flag(s_skip, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(s_skip, 10);
  on_click(s_skip, finish);
}

static void refresh() {
  const Step& step = steps()[s_step];
  set_text(s_heading, "%s", step.heading);
  set_text(s_text, "%s", step.text.c_str());
  show(s_cat, step.pictures.empty());
  if (step.pictures.empty()) {
    set_sprite(s_cat, cat_sprite("happy", game().state.shown_stage));
    dress_cat(s_cat, game());
  }
  for (int i = 0; i < kMaxPictures; i++) {
    bool used = i < (int)step.pictures.size();
    show(s_pictures[i], used);
    if (used) set_sprite(s_pictures[i], step.pictures[i]);
  }
  for (int i = 0; i < (int)s_dots.size(); i++) set_bg_color(s_dots[i], i == s_step ? colors::pink : colors::backdrop);
  show(s_back, s_step > 0);
  show(s_skip, !last_step());
  set_text(button_label(s_next), last_step() ? "Let's go!" : "Next");
}

const Overlay tutorial_overlay = {
    .name = "Tutorial",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
