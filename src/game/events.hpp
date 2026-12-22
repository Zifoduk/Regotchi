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
  Drank,         // value = glasses today
  WaterDue,      // value = glasses still to drink today (the hourly reminder)
  UndidDrink,    // value = glasses today
  PillTaken,     // value = vitamin index, text = vitamin name
  VitaminUndone, // value = vitamin index, text = vitamin name
  VitaminDue,    // value = vitamin index, text = vitamin name

  // ---- Weight
  WeightLogged, // value = kg x 10
  WeighInDue,
  WeightMilestone, // value = whole kg lost so far
  NewBestShape,    // value = 7-day average x 10
  StageChanged,    // value = new body stage
  PlanWeekMet,     // value = plan week number

  // ---- Tasks
  TaskDone,   // value = task id, text = title
  TaskUndone, // value = task id, text = title
  TaskDue,    // value = task id, text = title

  // ---- The cat
  Petted, // value = pets today
  Played, // value = pets today

  // ---- Activity timer
  ActivityStarted, // value = type, text = type name
  ActivityPaused,
  ActivityResumed,
  ActivityLogged, // value = minutes saved, text = type name
  ActivityDiscarded,
  ActivityTooShort,
  ActivityCapped, // value = the cap in minutes
  ActivityDue,    // value = minutes still to do today (the daily reminder)

  // ---- Rewards
  LevelUp,            // value = new level
  QuestDone,          // value = quest slot, text = quest text
  PerfectDay,         // value = bonus coins
  StreakFreezeUsed,   // value = the streak that was saved
  StreakFreezeEarned, // value = freezes now held
  BossDefeated,       // value = week, text = boss name
  NewBoss,            // value = week, text = boss name
  BossHit,            // value = damage done (a habit logged hurt this week's boss)
  BossLoot,           // value = room item, text = item name (dropped by the boss just beaten)

  // ---- The cat's room
  ItemUnlocked, // value = room item, text = item name (a level-up put it in the shop)
  ItemBought,   // value = room item, text = item name
  GiftFound,    // value = presents waiting to be opened
  GiftOpened,   // value = room item, or -1 when it held coins; text = item name, or "60 coins"

  // ---- Alarm
  AlarmRinging,
  AlarmStopped,

  // ---- Focus expedition
  FocusStarted, // value = minutes, text = the theme's journey ("Nature walk")
  FocusDone,    // value = coins earned, text = the theme's treasure ("Champion's belt")
  FocusFailed,  // value = coins kept from the checkpoints, text = "kept 6 coins" or "no loot"
  Checkpoint,    // value = coins found, text = what happened ("Duck pond reached", "Iron golem beaten")
  ExtraMile,     // value = coins, text = the theme's name for it and its number ("Encore 2")
  PersonalBest,  // value = minutes beaten, text = the activity type ("Walk")
  SouvenirFound, // value = souvenir (-1 = all found: coins instead), text = its name or "+10 coins"

  // ---- Focus sessions (pomodoro)
  PomodoroFocusStarted, // value = the round starting
  PomodoroFocusDone,    // value = the round just finished
  PomodoroBreakStarted, // value = minutes
  PomodoroSessionDone,  // value = focus rounds finished
  PomodoroRoundBonus,   // value = coins, text = "+20 XP  +8 coins" (a round's expedition bonus)
  PomodoroTaskBonus,    // value = coins, text = "+10 XP  +4 coins" (a task's expedition bonus)
  PomodoroStopped,      // value = coins kept, text = "loot kept  +20 XP  +8 coins" or "no loot"
  PomodoroSkipped,      // value = focus rounds skipped so far, text = "-15 XP  -6 coins" (bonuses lost and penalty)
  TripDone,             // value = (int)TripKind: an expedition is over and its report waits on Home

  NewDay, // value = the new game day
};

struct Event {
  EventType type;
  int value = 0;
  std::string text;
};

} // namespace pet
