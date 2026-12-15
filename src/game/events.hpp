// Events: the game's way of saying "something just happened".
//
// The game never draws anything. When something worth showing happens (a level-up, a
// reminder, a quest done), it adds an Event to a list. The UI collects that list after
// every action and every second (Game::take_events) and turns each event into a
// pop-up message, a sound or a cat animation (see ui/notifications.cpp and the home page).
#pragma once
#include <string>

namespace pet {

// Each event can carry a number (value) and a piece of text (text); the comment says which.
enum class EventType {
  // ---- Water and vitamins
  Drank,                // value = glasses today
  WaterDue,             // value = glasses still to drink today (the hourly reminder)
  UndidDrink,           // value = glasses today
  PillTaken,            // value = vitamin index, text = vitamin name
  VitaminUndone,        // value = vitamin index, text = vitamin name
  VitaminDue,           // value = vitamin index, text = vitamin name

  // ---- Weight
  WeightLogged,         // value = kg x 10
  WeighInDue,
  WeightMilestone,      // value = whole kg lost so far
  NewBestShape,         // value = 7-day average x 10
  StageChanged,         // value = new body stage
  PlanWeekMet,          // value = plan week number

  // ---- Tasks
  TaskDone,             // value = task id, text = title
  TaskUndone,           // value = task id, text = title
  TaskDue,              // value = task id, text = title

  // ---- The cat
  Petted,               // value = pets today
  Played,               // value = pets today

  // ---- Activity timer
  ActivityStarted,      // value = type, text = type name
  ActivityPaused,
  ActivityResumed,
  ActivityLogged,       // value = minutes saved, text = type name
  ActivityDiscarded,
  ActivityTooShort,
  ActivityCapped,       // value = the cap in minutes
  ActivityDue,          // value = minutes still to do today (the daily reminder)

  // ---- Rewards
  LevelUp,              // value = new level
  QuestDone,            // value = quest slot, text = quest text
  PerfectDay,           // value = bonus coins
  StreakFreezeUsed,     // value = the streak that was saved
  StreakFreezeEarned,   // value = freezes now held
  BossDefeated,         // value = week, text = boss name
  NewBoss,              // value = week, text = boss name

  // ---- Alarm
  AlarmRinging,
  AlarmStopped,

  // ---- Focus expedition
  FocusStarted,         // value = minutes
  FocusDone,            // value = coins earned
  FocusFailed,

  NewDay,               // value = the new game day
};

struct Event {
  EventType type;
  int value = 0;
  std::string text;
};

}  // namespace pet
