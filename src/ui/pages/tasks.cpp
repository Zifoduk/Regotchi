// Tasks: today's to-do list. Tap a task to tick it off (or tap again to undo).
// "+ New task" opens the New task overlay, where you say the task out loud.
#include "ui/page.hpp"

namespace ui {

static const int kRows = pet::balance::kMaxTasksShown;

// ============================================================ Widgets
static lv_obj_t* s_summary;      // "1 of 3 done - streak 2"
static lv_obj_t* s_empty;        // shown when there are no tasks
static lv_obj_t* s_rows[kRows];  // one button per task
static int s_row_task_id[kRows]; // which task each row shows (0 = none)

static void tap_row(int row) {
  int id = s_row_task_id[row];
  if (id <= 0) return;
  for (const pet::Task& task : game().state.tasks) {
    if (task.id != id) continue;
    if (task.done_day != -1) {
      game().undo_task(id, now());
    } else {
      game().complete_task(id, now());
      toast_undo("Done: " + task.title, [id] { game().undo_task(id, now()); });
    }
    return;
  }
}

static void create(lv_obj_t* tile) {
  page_title(tile, "Tasks");
  s_summary = label(tile, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_summary, LV_ALIGN_TOP_MID, 0, 76);

  for (int row = 0; row < kRows; row++) {
    s_rows[row] = button(tile, "", colors::tasks, 330, 46);
    lv_obj_set_style_radius(s_rows[row], 14, 0);
    lv_obj_align(s_rows[row], LV_ALIGN_TOP_MID, 0, 104 + row * 54);
    lv_obj_t* text = button_label(s_rows[row]);
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_DOTS);  // "..." if too long
    lv_obj_set_width(text, 300);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_LEFT, 0);
    on_click(s_rows[row], [row] { tap_row(row); });
  }

  s_empty = label(tile, &lv_font_montserrat_16, colors::dim, "No tasks for today.\nTap  + New task  and say it.");
  lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, -40);

  lv_obj_t* add = button(tile, LV_SYMBOL_PLUS " New task", colors::tasks, 200, 48);
  button_fill(add, colors::tasks, colors::ink);
  lv_obj_align(add, LV_ALIGN_TOP_MID, 0, 326);
  on_click(add, [] { open_overlay(new_task_overlay); });
}

static void refresh() {
  pet::Time t = now();
  int today = pet::day_of(t);
  std::vector<const pet::Task*> list = game().tasks_today(t);
  int done = 0;
  for (const pet::Task* task : list)
    if (task->done_day == today) done++;
  set_text(s_summary, "%d of %d done  -  streak %d", done, (int)list.size(), game().state.streaks.tasks);
  show(s_empty, list.empty());

  for (int row = 0; row < kRows; row++) {
    if (row >= (int)list.size()) {  // more rows than tasks: hide the rest
      show(s_rows[row], false);
      s_row_task_id[row] = 0;
      continue;
    }
    const pet::Task* task = list[row];
    s_row_task_id[row] = task->id;
    show(s_rows[row], true);
    bool is_done = task->done_day != -1;
    std::string due = task->due_minute >= 0 ? clock_text(task->due_minute) + "  " : "";
    lv_obj_t* text = button_label(s_rows[row]);
    set_text(text, "%s  %s%s", is_done ? LV_SYMBOL_OK : "  ", due.c_str(), task->title.c_str());
    set_text_color(text, is_done ? colors::dim : colors::text);
    lv_obj_set_style_bg_color(s_rows[row], is_done ? lv_color_mix(colors::tasks, colors::panel, 60) : colors::panel, 0);
  }
}

const Page tasks_page = {
    .name = "Tasks",
    .create = create,
    .refresh = refresh,
    .background = "view_3",
};

}  // namespace ui
