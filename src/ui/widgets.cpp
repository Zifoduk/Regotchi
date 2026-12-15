// The building blocks declared in widgets.hpp.
#include "ui/widgets.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "game/time_util.hpp"
#include "sprites.h" // generated from assets/sprites/ by tools/png2c.py
#include "ui/page.hpp"

namespace ui {

// ============================================================ Widgets

lv_obj_t* label(lv_obj_t* parent, const lv_font_t* font, lv_color_t color, const char* text) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_text(l, text);
  return l;
}

lv_obj_t* button(lv_obj_t* parent, const char* text, lv_color_t color, int width, int height) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_set_size(b, width, height);
  lv_obj_set_style_bg_color(b, colors::panel, 0);
  lv_obj_set_style_border_color(b, color, 0);
  lv_obj_set_style_border_width(b, 2, 0);
  lv_obj_set_style_radius(b, height / 2, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_bg_color(b, color, LV_STATE_PRESSED); // lights up while pressed
  lv_obj_t* l = label(b, &lv_font_montserrat_16, colors::text, text);
  lv_obj_center(l);
  return b;
}

lv_obj_t* button_label(lv_obj_t* button) {
  return lv_obj_get_child(button, 0);
}

void button_fill(lv_obj_t* button, lv_color_t fill, lv_color_t text_color) {
  lv_obj_set_style_bg_color(button, fill, 0);
  for (uint32_t i = 0; i < lv_obj_get_child_count(button); i++) {
    lv_obj_t* child = lv_obj_get_child(button, (int32_t)i);
    if (lv_obj_check_type(child, &lv_label_class)) lv_obj_set_style_text_color(child, text_color, 0);
  }
}

lv_obj_t* sprite(lv_obj_t* parent, const std::string& name, int scale) {
  lv_obj_t* img = lv_image_create(parent);
  const lv_image_dsc_t* picture = sprite_get(name.c_str());
  if (!picture) {
    LV_LOG_WARN("missing sprite %s", name.c_str());
    return img;
  }
  lv_image_set_src(img, picture);
  lv_obj_set_size(img, picture->header.w * scale, picture->header.h * scale);
  lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
  lv_image_set_antialias(img, false); // keep the pixels square and sharp
  return img;
}

void set_sprite(lv_obj_t* img, const std::string& name) {
  const lv_image_dsc_t* picture = sprite_get(name.c_str());
  if (!picture) {
    LV_LOG_WARN("missing sprite %s", name.c_str());
    return;
  }
  if (lv_image_get_src(img) != picture) lv_image_set_src(img, picture); // only redraw if it changed
}

lv_obj_t* background(lv_obj_t* parent, const std::string& name) {
  lv_obj_t* img = sprite(parent, name, 1);
  lv_obj_set_size(img, kScreen, kScreen);
  lv_obj_align(img, LV_ALIGN_CENTER, 0, 0);
  lv_obj_move_background(img);
  return img;
}

lv_obj_t* backdrop(lv_obj_t* parent, int diameter) {
  lv_obj_t* disc = lv_obj_create(parent);
  lv_obj_remove_style_all(disc);
  lv_obj_set_size(disc, diameter, diameter);
  lv_obj_set_style_radius(disc, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(disc, colors::backdrop, 0);
  lv_obj_set_style_bg_opa(disc, LV_OPA_COVER, 0);
  lv_obj_remove_flag(disc, LV_OBJ_FLAG_CLICKABLE);
  return disc;
}

lv_obj_t* ring(lv_obj_t* parent, int size, int width, int start_deg, int end_deg, lv_color_t color) {
  lv_obj_t* arc = lv_arc_create(parent);
  lv_obj_set_size(arc, size, size);
  lv_obj_center(arc);
  lv_arc_set_bg_angles(arc, start_deg, end_deg);
  lv_arc_set_range(arc, 0, 100);
  lv_arc_set_value(arc, 0);
  lv_obj_remove_style(arc, nullptr, LV_PART_KNOB); // no draggable knob: it only shows progress
  lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_arc_width(arc, width, LV_PART_MAIN);
  lv_obj_set_style_arc_width(arc, width, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, color, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(arc, color, LV_PART_MAIN);
  lv_obj_set_style_arc_opa(arc, LV_OPA_20, LV_PART_MAIN); // the empty part is faint
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(arc, true, LV_PART_MAIN);
  return arc;
}

lv_obj_t* page_ring(lv_obj_t* parent, lv_color_t color) {
  return ring(parent, kScreen - 16, 12, 115, 425, color);
}

lv_obj_t* bar(lv_obj_t* parent, int width, int height, lv_color_t color) {
  lv_obj_t* b = lv_bar_create(parent);
  lv_obj_set_size(b, width, height);
  lv_bar_set_range(b, 0, 100);
  lv_obj_set_style_bg_color(b, color, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(b, LV_OPA_20, LV_PART_MAIN);
  lv_obj_set_style_bg_color(b, color, LV_PART_INDICATOR);
  return b;
}

lv_obj_t* page_title(lv_obj_t* parent, const char* text) {
  lv_obj_t* title = label(parent, &lv_font_montserrat_20, colors::pink, text);
  lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 44);
  return title;
}

lv_obj_t* make_switch(lv_obj_t* parent) {
  lv_obj_t* sw = lv_switch_create(parent);
  // The colour of the switch when it is on.
  lv_obj_set_style_bg_color(sw, colors::accent, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
  return sw;
}

void set_switch(lv_obj_t* sw, bool on) {
  if (on == lv_obj_has_state(sw, LV_STATE_CHECKED)) return;
  if (on)
    lv_obj_add_state(sw, LV_STATE_CHECKED);
  else
    lv_obj_remove_state(sw, LV_STATE_CHECKED);
}

lv_obj_t* container(lv_obj_t* parent) {
  lv_obj_t* box = lv_obj_create(parent);
  lv_obj_remove_style_all(box); // no background, border or padding
  lv_obj_set_size(box, kScreen, kScreen);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE); // let touches through to what's behind
  return box;
}

void show(lv_obj_t* widget, bool visible) {
  bool hidden = lv_obj_has_flag(widget, LV_OBJ_FLAG_HIDDEN);
  if (visible == !hidden) return;
  if (visible)
    lv_obj_remove_flag(widget, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(widget, LV_OBJ_FLAG_HIDDEN);
}

void set_text(lv_obj_t* l, const char* fmt, ...) {
  char text[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(text, sizeof text, fmt, args);
  va_end(args);
  if (std::strcmp(lv_label_get_text(l), text) != 0) lv_label_set_text(l, text); // avoid needless redraws
}

void set_text_color(lv_obj_t* l, lv_color_t color) {
  lv_obj_set_style_text_color(l, color, 0);
}

// ============================================================ Reacting to touches
//
// LVGL calls a plain C function when something happens to a widget, and passes it one
// pointer ("user data") of our choosing. We store the Action in that pointer, so the
// one function run_action() can run any Action. The Action is deleted with its widget.

static void run_action(lv_event_t* e) {
  Action* action = (Action*)lv_event_get_user_data(e);
  (*action)();
  update();
}

static void delete_action(lv_event_t* e) {
  delete (Action*)lv_event_get_user_data(e);
}

void on_lv_event(lv_obj_t* widget, lv_event_code_t event, Action action) {
  Action* kept = new Action(std::move(action));
  lv_obj_add_event_cb(widget, run_action, event, kept);
  lv_obj_add_event_cb(widget, delete_action, LV_EVENT_DELETE, kept);
}

void on_click(lv_obj_t* widget, Action action) {
  on_lv_event(widget, LV_EVENT_CLICKED, std::move(action));
}

void on_click_and_repeat(lv_obj_t* widget, Action action) {
  on_lv_event(widget, LV_EVENT_CLICKED, action);
  on_lv_event(widget, LV_EVENT_LONG_PRESSED_REPEAT, std::move(action));
}

void on_hold(lv_obj_t* widget, const char* hint, Action action) {
  // SHORT_CLICKED, not CLICKED: LVGL sends CLICKED after a long press too.
  on_lv_event(widget, LV_EVENT_SHORT_CLICKED, [hint] { toast(hint); });
  on_lv_event(widget, LV_EVENT_LONG_PRESSED, std::move(action));
}

void on_toggle(lv_obj_t* sw, std::function<void(bool on)> action) {
  on_lv_event(sw, LV_EVENT_VALUE_CHANGED, [sw, action] { action(lv_obj_has_state(sw, LV_STATE_CHECKED)); });
}

// A stroke adds up how far the finger has moved since it touched down.
struct Stroke {
  int distance_needed;
  int moved = 0;
  Action action;
};

static void stroke_event(lv_event_t* e) {
  Stroke* stroke = (Stroke*)lv_event_get_user_data(e);
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_PRESSED) {
    stroke->moved = 0; // finger down: start counting
  } else if (code == LV_EVENT_PRESSING) {
    lv_point_t step;
    lv_indev_get_vect(lv_indev_active(), &step); // how far the finger moved since last time
    stroke->moved += std::abs(step.x) + std::abs(step.y);
    if (stroke->moved > stroke->distance_needed) {
      stroke->moved = 0;
      stroke->action();
      update();
    }
  } else if (code == LV_EVENT_DELETE) {
    delete stroke;
  }
}

void on_stroke(lv_obj_t* widget, int distance, Action action) {
  Stroke* stroke = new Stroke{distance, 0, std::move(action)};
  lv_obj_add_event_cb(widget, stroke_event, LV_EVENT_PRESSED, stroke);
  lv_obj_add_event_cb(widget, stroke_event, LV_EVENT_PRESSING, stroke);
  lv_obj_add_event_cb(widget, stroke_event, LV_EVENT_DELETE, stroke);
}

// ============================================================ Text

std::string format(const char* fmt, ...) {
  char text[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(text, sizeof text, fmt, args);
  va_end(args);
  return text;
}

std::string clock_text(int minute) {
  minute = ((minute % 1440) + 1440) % 1440; // 1440 minutes in a day: 25:00 -> 01:00
  return format("%02d:%02d", minute / 60, minute % 60);
}

std::string date_text(int game_day) {
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  int year, month, day;
  pet::date_of(pet::day_start(game_day), year, month, day);
  return format("%d %s", day, kMonths[(month - 1) % 12]);
}

std::string cat_sprite(const char* mood, int body_stage) {
  return format("cat_%s_s%d", mood, body_stage);
}

} // namespace ui
