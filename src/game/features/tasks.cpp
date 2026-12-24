// Tasks: a to-do list for today. Tasks are added by voice (see task_parse.cpp and
// the New task overlay), ticked off on the Tasks page, and remind you at their time.
#include <algorithm>

#include "game/game.hpp"

namespace pet {

static const int kNoTime = 99999; // sorts tasks without a time after the ones with a time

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
    DayLog& today = edit_day(d);
    today.tasks_done++;
    // Only the first kTaskRewardsPerDay of a day pay; the rest still count for goals. Done by its time (a task of
    // today's with a time), one that paid also pays the on-time bonus.
    bool paid = earn(Source::Task, d).xp > 0;
    bool for_today = task.day == d || task.day == -1;
    if (paid && for_today && task.due_minute >= 0 && day_minute(now) <= task.due_minute) {
      task.on_time = true;
      earn(Source::OnTime, d, on_time_bonus(Source::Task));
    }
    emit(EventType::TaskDone, id, task.title);
    pomodoro_task_bonus(id, now, false); // features/pomodoro.cpp: in a focus round, the expedition's bonus
    check_goals(now);
    return;
  }
}

void Game::undo_task(int id, Time now) {
  for (Task& task : state.tasks) {
    if (task.id != id || task.done_day == -1) continue;
    int d = task.done_day;
    DayLog& done_on = edit_day(d);
    unearn(Source::Task, d); // past the day's cap, nothing was paid, so nothing is paid back
    if (task.on_time) {
      task.on_time = false;
      unearn(Source::OnTime, d, on_time_bonus(Source::Task));
    }
    done_on.tasks_done = std::max(0, done_on.tasks_done - 1);
    pomodoro_undo_task_bonus(id, now); // features/pomodoro.cpp
    task.done_day = -1;
    emit(EventType::TaskUndone, id, task.title);
    recheck_goals(d); // features/goals.cpp
    return;
  }
}

// Today's list: tasks for today, tasks with no date, overdue open tasks, and
// anything completed today. Grouped as the Tasks page shows them: completed first
// (they stay at the top), then late ones (task_overdue), then the rest; each group
// in due time order.
std::vector<const Task*> Game::tasks_today(Time now) const {
  int d = day_of(now);
  std::vector<const Task*> list;
  for (const Task& task : state.tasks) {
    bool open = task.done_day == -1;
    bool for_today = task.day == d || task.day == -1 || (task.day < d && open); // overdue ones carry over
    if (for_today && (open || task.done_day == d)) list.push_back(&task);
  }
  auto group = [&](const Task* task) { return task->done_day != -1 ? 0 : task_overdue(*task, now) ? 1 : 2; };
  std::stable_sort(list.begin(), list.end(), [&](const Task* a, const Task* b) {
    int a_group = group(a), b_group = group(b);
    if (a_group != b_group) return a_group < b_group;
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

bool Game::task_overdue(const Task& task, Time now) const {
  if (task.done_day != -1 || task.due_minute < 0 || quiet_hours(now)) return false;
  int d = day_of(now);
  if (task.day > d) return false;
  if (task.day >= 0 && task.day < d) return true; // from an earlier day and still open
  return day_minute(now) >= task.due_minute + balance::kTaskIgnoredMin;
}

bool Game::tasks_cleared(Time now) const {
  std::vector<const Task*> list = tasks_today(now);
  for (const Task* task : list)
    if (task->done_day == -1) return false;
  return !list.empty();
}

// Once a second: remind about each task when its time comes (once, never in quiet hours).
void Game::tick_tasks(Time now) {
  if (quiet_hours(now)) return;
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

} // namespace pet
