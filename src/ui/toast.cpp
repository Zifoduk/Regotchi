// Toasts: the pop-up messages near the top of the screen.
// Messages wait in a queue and show one after another. A message with an Undo
// button stays up a little longer, and shows straight away: only the newest action
// can be undone, so it replaces older Undo messages, and a plain message it cuts
// short shows again after it.
#include <deque>

#include "ui/ui.hpp"

namespace ui {

static const uint32_t kShowMs = 2600;
static const uint32_t kShowWithUndoMs = 4000;

struct Message {
  std::string text;
  std::function<void()> undo; // empty if there is no Undo button
};

static lv_obj_t* s_toast = nullptr; // the pink pill
static lv_obj_t* s_text = nullptr;
static lv_obj_t* s_undo_button = nullptr;
static std::deque<Message> s_waiting; // messages not shown yet
static std::function<void()> s_undo;  // what Undo does for the message on screen
static std::string s_shown;           // the text of the message on screen
static uint32_t s_hide_at = 0;        // when the message on screen goes away

static bool on_screen() {
  return !lv_obj_has_flag(s_toast, LV_OBJ_FLAG_HIDDEN);
}

static void show_next() {
  if (s_waiting.empty()) {
    show(s_toast, false);
    s_undo = nullptr;
    return;
  }
  Message message = std::move(s_waiting.front());
  s_waiting.pop_front();
  lv_label_set_text(s_text, message.text.c_str());
  s_shown = message.text;
  s_undo = std::move(message.undo);
  bool has_undo = (bool)s_undo;
  show(s_undo_button, has_undo);
  show(s_toast, true);
  lv_obj_move_foreground(s_toast);
  s_hide_at = lv_tick_get() + (has_undo ? kShowWithUndoMs : kShowMs);
}

static void add(Message message) {
  if (!message.undo) {
    s_waiting.push_back(std::move(message));
    if (!on_screen()) show_next();
    return;
  }
  // Older Undo messages can no longer undo anything: drop the waiting ones.
  std::erase_if(s_waiting, [](const Message& waiting) { return (bool)waiting.undo; });
  // A plain message on screen is cut short and shows again afterwards; an Undo one is simply replaced.
  if (on_screen() && !s_undo) s_waiting.push_front({s_shown, nullptr});
  s_waiting.push_front(std::move(message));
  show_next();
}

void toast(const std::string& text) {
  add({text, nullptr});
}
void toast_undo(const std::string& text, std::function<void()> undo) {
  add({text, std::move(undo)});
}

void toast_init() {
  s_toast = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(s_toast);
  lv_obj_set_size(s_toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT); // as big as the text
  lv_obj_set_style_max_width(s_toast, 320, 0);
  lv_obj_set_style_bg_color(s_toast, colors::pink, 0);
  lv_obj_set_style_bg_opa(s_toast, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(s_toast, 22, 0);
  lv_obj_set_style_pad_hor(s_toast, 16, 0);
  lv_obj_set_style_pad_ver(s_toast, 8, 0);
  lv_obj_set_style_pad_column(s_toast, 10, 0);
  lv_obj_set_flex_flow(s_toast, LV_FLEX_FLOW_ROW); // text and Undo button side by side
  lv_obj_set_flex_align(s_toast, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_align(s_toast, LV_ALIGN_TOP_MID, 0, 40); // over the clock/title, never over the cat

  s_text = label(s_toast, &lv_font_montserrat_16, colors::ink);
  lv_label_set_long_mode(s_text, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_style_max_width(s_text, 260, 0);
  lv_obj_set_width(s_text, LV_SIZE_CONTENT);

  s_undo_button = lv_button_create(s_toast);
  lv_obj_set_size(s_undo_button, 70, 32);
  lv_obj_set_style_radius(s_undo_button, 16, 0);
  lv_obj_set_style_bg_color(s_undo_button, colors::ink, 0);
  lv_obj_set_style_shadow_width(s_undo_button, 0, 0);
  lv_obj_t* undo_text = label(s_undo_button, &lv_font_montserrat_16, colors::pink, "Undo");
  lv_obj_center(undo_text);
  on_click(s_undo_button, [] {
    std::function<void()> undo = std::move(s_undo);
    s_undo = nullptr;
    if (undo) undo();
    show_next();
  });
  show(s_toast, false);

  // Ten times a second: hide the message when its time is up.
  lv_timer_create(
      [](lv_timer_t*) {
        if (on_screen() && lv_tick_get() >= s_hide_at) show_next();
      },
      100, nullptr);
}

} // namespace ui
