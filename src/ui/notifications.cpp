// What the device says and plays when something happens in the game.
//
// One line per game event (see game/events.hpp). Change the words or the sound here.
//   message: the pop-up text. {value} and {text} are replaced by the event's value and
//            text (the comments in events.hpp say what they hold). nullptr = no pop-up.
//   sound:   a sound effect name from sound.cpp. nullptr = silent.
// Events not listed here show nothing. The cat's own reactions are on the home page.
#include "ui/ui.hpp"

namespace ui {

using pet::EventType;

struct Notification {
  EventType event;
  const char* message;
  const char* sound;
};

static const Notification kNotifications[] = {
    // ---- Rewards
    {EventType::LevelUp,            "Level up! Now level {value}",              "fanfare"},
    {EventType::QuestDone,          "Quest done: {text}",                       "reward"},
    {EventType::PerfectDay,         "PERFECT DAY! +{value} bonus coins",        "fanfare"},
    {EventType::StreakFreezeEarned, "Streak freeze earned",                     nullptr},
    {EventType::StreakFreezeUsed,   "A streak freeze saved your streak",        nullptr},
    {EventType::BossDefeated,       "You beat the {text}!",                     "fanfare"},
    {EventType::NewBoss,            "A {text} appeared!",                       nullptr},

    // ---- Weight
    {EventType::WeightMilestone,    "Milestone: {value} kg lost!",              "fanfare"},
    {EventType::NewBestShape,       "New best shape!",                          nullptr},
    {EventType::StageChanged,       "Your cat's body is changing...",           nullptr},
    {EventType::PlanWeekMet,        "Plan week {value} on target!",             "fanfare"},
    {EventType::WeightLogged,       nullptr,                                    "reward"},

    // ---- Reminders
    {EventType::VitaminDue,         "Time for your {text}",                     "remind"},
    {EventType::TaskDue,            "Due now: {text}",                          "remind"},
    {EventType::WeighInDue,         "Weigh-in due! Step on the scale",          "remind"},

    // ---- Activity timer
    {EventType::ActivityStarted,    nullptr,                                    "start"},
    {EventType::ActivityLogged,     "{text}: {value} min saved",                "reward"},
    {EventType::ActivityDiscarded,  "Activity discarded",                       nullptr},
    {EventType::ActivityTooShort,   "Under a minute - not saved",               nullptr},
    {EventType::ActivityCapped,     "4 hours! Timer paused - finish when you're ready", "remind"},

    // ---- Focus expedition
    {EventType::FocusStarted,       "Off on a {value} min expedition",          nullptr},
    {EventType::FocusDone,          "Back from the expedition with {value} coins", "reward"},
    {EventType::FocusFailed,        "Expedition cut short - no loot",           "sad"},

    // ---- Everyday actions (the action itself already shows its own pop-up)
    {EventType::Drank,              nullptr,                                    "drink"},
    {EventType::PillTaken,          nullptr,                                    "pill"},
    {EventType::TaskDone,           nullptr,                                    "reward"},
};

// Replace every `placeholder` in `text` with `with`.
static void replace(std::string& text, const std::string& placeholder, const std::string& with) {
  for (size_t at = text.find(placeholder); at != std::string::npos; at = text.find(placeholder, at + with.size()))
    text.replace(at, placeholder.size(), with);
}

void show_notification(const pet::Event& event) {
  for (const Notification& n : kNotifications) {
    if (n.event != event.type) continue;
    if (n.message) {
      std::string message = n.message;
      replace(message, "{value}", std::to_string(event.value));
      replace(message, "{text}", event.text);
      toast(message);
    }
    if (n.sound) sound(n.sound);
    return;
  }
}

}  // namespace ui
