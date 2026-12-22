// Session tasks (opened from the Focus page): pick which of today's tasks the focus session is for, so the
// Focus page only lists those rather than the whole Tasks list. Tap a task to step it through:
// not picked -> the whole session -> this round only -> not picked.
// "+ New" says a new task (the New task overlay): it goes on the main list and into the session.
#include "ui/page.hpp"

namespace ui {

static const int kRows = pet::balance::kMaxTasksListed; // as many as the Tasks page lists
static const int kRowWidth = 330;

// ============================================================ Widgets
static lv_obj_t* s_list;
static lv_obj_t* s_rows[kRows];
static lv_obj_t* s_tags[kRows]; // "Session" / "Round 2" on the right of each row
static lv_obj_t* s_empty;
static int s_row_task_id[kRows]; // which task each row shows (0 = none)

// Not picked -> the whole session -> this round only -> not picked.
static void tap_row(int row) {
  int id = s_row_task_id[row];
  if (id <= 0) return;
  pet::Game& g = game();
  int round = g.pomodoro_task_round(id);
  int next = round < 0 ? 0 : round == 0 ? g.pomodoro_planning_round() : -1;
  if (round < 0 && (int)g.state.pomodoro.tasks.size() >= pet::balance::kPomodoroMaxTasks) {
    toast(format("A session holds %d tasks", pet::balance::kPomodoroMaxTasks));
    return;
  }
  g.pomodoro_set_task(id, next);
  sound("tap");
}

static void create(lv_obj_t* layer) {
  page_title(layer, "Session tasks");
  lv_obj_t* hint = label(layer, &lv_font_montserrat_14, colors::dim, "Tap: session  >  this round  >  off");
  lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 72);

  s_list = lv_obj_create(layer);
  lv_obj_remove_style_all(s_list);
  lv_obj_set_size(s_list, kRowWidth + 10, 222);
  lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, 98);
  lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(s_list, 6, 0);
  lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
  for (int row = 0; row < kRows; row++) {
    s_rows[row] = button(s_list, "", colors::tasks, kRowWidth, 44);
    lv_obj_set_style_radius(s_rows[row], 14, 0);
    lv_obj_t* text = button_label(s_rows[row]);
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(text, 210);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(text, LV_ALIGN_LEFT_MID, 14, 0);
    s_tags[row] = label(s_rows[row], &lv_font_montserrat_14, colors::ink);
    lv_obj_align(s_tags[row], LV_ALIGN_RIGHT_MID, -14, 0);
    on_click(s_rows[row], [row] { tap_row(row); });
  }
  s_empty = label(layer, &lv_font_montserrat_16, colors::dim, "No open tasks today.\nTap  + New  and say one.");
  lv_obj_set_style_text_align(s_empty, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, -20);

  lv_obj_t* add = button(layer, LV_SYMBOL_PLUS " New", colors::tasks, 120, 46);
  lv_obj_align(add, LV_ALIGN_TOP_MID, -68, 334);
  on_click(add, new_task_for_focus);
  lv_obj_t* done = button(layer, LV_SYMBOL_OK " Done", colors::vitamins, 120, 46);
  button_fill(done, colors::vitamins, colors::ink);
  lv_obj_align(done, LV_ALIGN_TOP_MID, 68, 334);
  on_click(done, [] { close_overlay(pomodoro_tasks_overlay); });
}

static void refresh() {
  const pet::Game& g = game();
  std::vector<const pet::Task*> list = g.pomodoro_candidates(now());
  show(s_empty, list.empty());
  for (int row = 0; row < kRows; row++) {
    if (row >= (int)list.size()) {
      show(s_rows[row], false);
      s_row_task_id[row] = 0;
      continue;
    }
    const pet::Task& task = *list[row];
    int round = g.pomodoro_task_round(task.id);
    bool picked = round >= 0;
    s_row_task_id[row] = task.id;
    show(s_rows[row], true);
    set_text(button_label(s_rows[row]), "%s  %s", task.done_day != -1 ? LV_SYMBOL_OK : " ", task.title.c_str());
    set_text_color(button_label(s_rows[row]), picked ? colors::ink : colors::text);
    set_bg_color(s_rows[row], picked ? colors::tasks : colors::panel);
    show(s_tags[row], picked);
    if (round == 0)
      set_text(s_tags[row], "Session");
    else if (round > 0)
      set_text(s_tags[row], "Round %d", round);
  }
}

const Overlay pomodoro_tasks_overlay = {
    .name = "Session tasks",
    .create = create,
    .refresh = refresh,
};

} // namespace ui
