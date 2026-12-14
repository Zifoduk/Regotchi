// Tasks: a to-do list for today. Tasks are added by voice (see task_parse.cpp and
// the New task overlay), ticked off on the Tasks page, and remind you at their time.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

static const int kNoTime = 99999;  // sorts tasks without a time after the ones with a time

int Game::add_task(const std::string& title, int d, int due_minute) {
  Task task;
  task.id = state.next_task_id++;
  task.title = title;
  task.day = d;
  task.due_minute = due_minute;
  state.tasks.push_back(task);
  needs_save = true;
  return task.id;
}

void Game::complete_task(int id, Time now) {
  tick(now);
  int d = day_of(now);
  for (Task& task : state.tasks) {
    if (task.id != id || task.done_day != -1) continue;
    task.done_day = d;
    edit_day(d).tasks_done++;
    give_reward(d, balance::kRewardTask);
    emit(EventType::TaskDone, id, task.title);
    check_goals(now);
    return;
  }
}

void Game::undo_task(int id, Time now) {
  for (Task& task : state.tasks) {
    if (task.id != id || task.done_day == -1) continue;
    DayLog& done_on = edit_day(task.done_day);
    done_on.tasks_done = std::max(0, done_on.tasks_done - 1);
    take_back_reward(day_of(now), balance::kRewardTask);
    task.done_day = -1;
    emit(EventType::TaskUndone, id, task.title);
    return;
  }
}

// Today's list: tasks for today, tasks with no date, overdue open tasks, and
// anything completed today. Open tasks come first, then by due time.
std::vector<const Task*> Game::tasks_today(Time now) const {
  int d = day_of(now);
  std::vector<const Task*> list;
  for (const Task& task : state.tasks) {
    bool open = task.done_day == -1;
    bool for_today = task.day == d || task.day == -1 || (task.day < d && open);  // overdue ones carry over
    if (for_today && (open || task.done_day == d)) list.push_back(&task);
  }
  std::stable_sort(list.begin(), list.end(), [](const Task* a, const Task* b) {
    bool a_done = a->done_day != -1, b_done = b->done_day != -1;
    if (a_done != b_done) return !a_done;
    int a_time = a->due_minute < 0 ? kNoTime : a->due_minute;
    int b_time = b->due_minute < 0 ? kNoTime : b->due_minute;
    return a_time < b_time;
  });
  return list;
}

const Task* Game::next_task(Time now) const {
  int d = day_of(now);
  for (const Task* task : tasks_today(now))
    if (task->done_day == -1 && (task->day == d || task->day == -1 || task->day < d)) return task;
  return nullptr;
}

// Once a second: remind about each task when its time comes (once).
void Game::tick_tasks(Time now) {
  int d = day_of(now);
  int minute = day_minute(now);
  for (Task& task : state.tasks) {
    if (task.done_day != -1 || task.reminded || task.due_minute < 0) continue;
    bool for_today = task.day == d || task.day == -1;
    if (for_today && minute >= task.due_minute) {
      task.reminded = true;
      emit(EventType::TaskDue, task.id, task.title);
    }
  }
}

}  // namespace pet
