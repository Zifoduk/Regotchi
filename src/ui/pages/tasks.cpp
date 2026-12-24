// Tasks: today's to-do list. Tap a task to tick it off (or tap again to undo).
// The list scrolls, in three groups under their own headings: Done (green, at the top), Late (red,
// flashing: 15 minutes past their time) and To do. A "more" chip at the bottom shows when the list
// goes on below, and a small up arrow at the top when it goes on above; tap either to scroll.
// The list starts at the bottom each time you come to the page, and jumps there when a task is added.
// "+ New task" opens the New task overlay, where you say or type the task.
#include "ui/page.hpp"

namespace ui {

static const int kRows = pet::balance::kMaxTasksListed;
static const int kListTop = 112, kListHeight = 204; // the scrolling area, between the summary and "+ New task"
static const int kRowWidth = 330;

enum Group { kDone, kLate, kToDo, kGroups };
static const char* const kGroupNames[kGroups] = {"Done", "Late", "To do"};

// ============================================================ Widgets
static lv_obj_t* s_summary;           // "1 of 3 done - streak 2"
static lv_obj_t* s_empty;             // shown when there are no tasks
static lv_obj_t* s_list;              // the scrolling list: headings and rows
static lv_obj_t* s_headings[kGroups]; // "Done", "Late", "To do", each with a line under it
static lv_obj_t* s_rows[kRows];       // one button per task
static lv_obj_t* s_more;              // "v 2 more" at the bottom of the list
static lv_obj_t* s_up;                // a small "^" at the top of the list
static int s_row_task_id[kRows];      // which task each row shows (0 = none)

// ============================================================ Page state
static int s_seen_next_task_id = 0; // game().state.next_task_id last refresh: a change means a task was added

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

static lv_color_t group_color(int group) {
  return group == kDone ? colors::vitamins : group == kLate ? colors::alert : colors::tasks;
}

// A group heading: its name in the group's colour, over a line across the list.
static lv_obj_t* heading(int group) {
  lv_obj_t* text = label(s_list, &lv_font_montserrat_16, group_color(group), kGroupNames[group]);
  lv_obj_set_width(text, kRowWidth);
  lv_obj_set_style_pad_top(text, 6, 0);
  lv_obj_set_style_pad_bottom(text, 2, 0);
  lv_obj_set_style_border_side(text, LV_BORDER_SIDE_BOTTOM, 0);
  lv_obj_set_style_border_width(text, 2, 0);
  lv_obj_set_style_border_color(text, group_color(group), 0);
  return text;
}

// Put a widget at `index` among the list's children (flex lays them out in that order).
static void place(lv_obj_t* widget, int index) {
  if ((int)lv_obj_get_index(widget) != index) lv_obj_move_to_index(widget, index);
}

// True while this page fills the screen (not swiping, not on another page).
static bool page_on_screen() {
  lv_area_t area;
  lv_obj_get_coords(lv_obj_get_parent(s_list), &area);
  return area.x1 == 0 && area.y1 == 0;
}

static void scroll_to_bottom(lv_anim_enable_t animate) {
  int bottom = lv_obj_get_scroll_bottom(s_list);
  if (bottom > 0) lv_obj_scroll_by_bounded(s_list, 0, -bottom, animate);
}

// How many tasks are below the bottom edge of the list (wholly or partly out of sight).
static int tasks_below() {
  lv_area_t list_area;
  lv_obj_get_coords(s_list, &list_area);
  int below = 0;
  for (int row = 0; row < kRows; row++) {
    if (s_row_task_id[row] == 0) continue;
    lv_area_t row_area;
    lv_obj_get_coords(s_rows[row], &row_area);
    if (row_area.y2 > list_area.y2) below++;
  }
  return below;
}

static void create(lv_obj_t* tile) {
  page_title(tile, "Tasks");
  s_summary = label(tile, &lv_font_montserrat_16, colors::dim);
  lv_obj_align(s_summary, LV_ALIGN_TOP_MID, 0, 70);

  // A vertical list that scrolls up and down; swiping sideways still changes page.
  s_list = lv_obj_create(tile);
  lv_obj_remove_style_all(s_list);
  lv_obj_set_size(s_list, kRowWidth + 10, kListHeight);
  lv_obj_align(s_list, LV_ALIGN_TOP_MID, 0, kListTop);
  lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(s_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(s_list, 8, 0);
  lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
  on_lv_event(s_list, LV_EVENT_SCROLL_END, [] {}); // the screen refresh after it updates the "more" chip

  for (int group = 0; group < kGroups; group++) s_headings[group] = heading(group);
  for (int row = 0; row < kRows; row++) {
    s_rows[row] = button(s_list, "", colors::tasks, kRowWidth, 46);
    lv_obj_set_style_radius(s_rows[row], 14, 0);
    lv_obj_t* text = button_label(s_rows[row]);
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_DOTS); // "..." if too long
    lv_obj_set_width(text, 300);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_LEFT, 0);
    on_click(s_rows[row], [row] { tap_row(row); });
  }

  // Sits over the bottom edge of the list (not in it, so it doesn't scroll away).
  s_more = button(tile, "", colors::tasks, 120, 30);
  button_fill(s_more, colors::tasks, colors::ink);
  lv_obj_align(s_more, LV_ALIGN_TOP_MID, 0, kListTop + kListHeight - 30);
  on_click(s_more, [] { lv_obj_scroll_by_bounded(s_list, 0, -(kListHeight - 60), LV_ANIM_ON); });

  // Much smaller, no words: just a hint that there is more above.
  s_up = button(tile, LV_SYMBOL_UP, colors::tasks, 32, 18);
  button_fill(s_up, colors::tasks, colors::ink);
  lv_obj_set_style_text_font(button_label(s_up), &lv_font_montserrat_14, 0);
  lv_obj_align(s_up, LV_ALIGN_TOP_MID, 0, kListTop - 20); // in the gap above the list
  on_click(s_up, [] { lv_obj_scroll_by_bounded(s_list, 0, kListHeight - 60, LV_ANIM_ON); });

  s_empty =
      label(tile, &lv_font_montserrat_16, colors::dim, "No tasks for today.\nTap  + New task  to say or type one.");
  lv_obj_align(s_empty, LV_ALIGN_CENTER, 0, -40);

  lv_obj_t* add = button(tile, LV_SYMBOL_PLUS " New task", colors::tasks, 200, 48);
  button_fill(add, colors::tasks, colors::ink);
  lv_obj_align(add, LV_ALIGN_TOP_MID, 0, 326);
  on_click(add, [] { open_overlay(new_task_overlay); });
}

static void refresh() {
  pet::Time t = now();
  int today = pet::day_of(t);
  std::vector<const pet::Task*> list = game().tasks_today(t); // already in group order
  int done = 0;
  for (const pet::Task* task : list)
    if (task->done_day == today) done++;
  set_text(s_summary, "%d of %d done  -  streak %d", done, (int)list.size(), game().state.streaks.tasks);
  show(s_empty, list.empty());

  // Lay the list out: each group's heading, then its rows. Unused headings and rows are hidden.
  int index = 0;
  int last_group = -1;
  for (int row = 0; row < kRows; row++) {
    if (row >= (int)list.size()) { // more rows than tasks: hide the rest
      show(s_rows[row], false);
      set_flashing(s_rows[row], false);
      s_row_task_id[row] = 0;
      continue;
    }
    const pet::Task* task = list[row];
    bool is_done = task->done_day != -1;
    bool overdue = game().task_overdue(*task, t);
    int group = is_done ? kDone : overdue ? kLate : kToDo;
    while (last_group < group) { // starting a new group: show its heading if it has tasks
      last_group++;
      show(s_headings[last_group], last_group == group);
      if (last_group == group) place(s_headings[group], index++);
    }
    place(s_rows[row], index++);

    s_row_task_id[row] = task->id;
    show(s_rows[row], true);
    std::string due = task->due_minute >= 0 ? clock_text(task->due_minute) + "  " : "";
    lv_obj_t* text = button_label(s_rows[row]);
    set_text(text, "%s  %s%s", is_done ? LV_SYMBOL_OK : "  ", due.c_str(), task->title.c_str());
    set_text_color(text, group == kDone ? colors::vitamins : group == kLate ? colors::alert : colors::text);
    set_bg_color(s_rows[row], is_done ? lv_color_mix(colors::vitamins, colors::panel, 70) : colors::panel);
    set_border_color(s_rows[row], group_color(group));
    set_flashing(s_rows[row], overdue);
  }
  while (last_group < kGroups - 1) show(s_headings[++last_group], false);

  lv_obj_update_layout(s_list);
  // Off screen, keep the list at the bottom so it shows that way when you come back (the page is
  // pictured as it is when a swipe starts). A new task: go to the bottom, sliding if it's on screen.
  bool on_screen = page_on_screen();
  bool task_added = game().state.next_task_id != s_seen_next_task_id;
  s_seen_next_task_id = game().state.next_task_id;
  if (!on_screen || task_added) scroll_to_bottom(on_screen ? LV_ANIM_ON : LV_ANIM_OFF);

  // The "more" chip while some tasks are still below the bottom edge; the up arrow while the list
  // is scrolled down from the top.
  show(s_up, lv_obj_get_scroll_top(s_list) > 0);
  int below = tasks_below();
  show(s_more, below > 0);
  if (below > 0) set_text(button_label(s_more), LV_SYMBOL_DOWN "  %d more", below);
}

const Page tasks_page = {
    .name = "Tasks",
    .create = create,
    .refresh = refresh,
    .background = "view_tasks",
};

} // namespace ui
