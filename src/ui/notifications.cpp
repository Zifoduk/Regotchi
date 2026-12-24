// What the device says and plays when something happens in the game.
//
// One line per game event (see game/events.hpp). Change the words or the sound here.
//   message: the pop-up text. {value} and {text} are replaced by the event's value and
//            text (the comments in events.hpp say what they hold). nullptr = no pop-up.
//   sound:   a sound effect name from sound.cpp. nullptr = silent.
//   wake:    true = light the screen up (from dimmed or off) so the pop-up can be read. For things
//            that happen on their own, like reminders; the alarm wakes the screen by itself (app.cpp). A
//            celebration that wakes the screen plays in full even though the screen was dimmed.
//   celebration, heading: a big moment's own animation (celebration.cpp). Its banner shows the heading (which may
//            hold {value} and {text} too) over the message instead of a pop-up, and the sound plays when it
//            starts (they queue up).
// Events not listed here show nothing. The cat's own reactions are on the home page.
#include "ui/ui.hpp"

namespace ui {

using pet::EventType;

struct Notification {
  EventType event;
  const char* message;
  const char* sound;
  bool wake = false;
  Celebration celebration = Celebration::None;
  const char* heading = ""; // the banner's big words, for a celebration
  bool action = false;      // the message is an action's own pop-up: what the action earned is added to it
};

static const Notification kNotifications[] = {
    // ---- Rewards
    {EventType::LevelUp, "Now level {value}", "levelup", false, Celebration::LevelUp, "Level up!"},
    {EventType::QuestDone, "Quest done: {text}", "quest", false, Celebration::Quest},
    {EventType::PerfectDay, "+{value} coins and a star", "perfect", false, Celebration::PerfectDay, "Perfect Day!"},
    {EventType::StreakFreezeEarned, "Streak freeze earned", nullptr},
    {EventType::StreakFreezeUsed, "A streak freeze saved your streak", nullptr},
    {EventType::BossDefeated, "You beat the {text}", "knockout", false, Celebration::KnockOut, "K.O.!"},
    {EventType::NewBoss, "A {text} appeared!", nullptr},
    {EventType::BossLoot, "It dropped a {text}", "fanfare", false, Celebration::Gift, "Boss loot!"},
    {EventType::BossHealed, "A slow day: the {text} healed {value} HP", nullptr},
    {EventType::ListCleared, "Every task done - list cleared!", "quest"},
    {EventType::WaterCombo, "{text} water reminders in a row: +{value} XP", "reward"},
    {EventType::ChallengeDone, "{text}", "fanfare", false, Celebration::Milestone, "Weekly challenge done!"},
    {EventType::StreakChest, "+{value} coins from the streak chest", "reward"},
    {EventType::TrophyWon, "{text}", "fanfare", false, Celebration::Milestone, "Trophy!"},
    {EventType::StreakMilestone, "+{text} stars", "fanfare", false, Celebration::Milestone, "{value}-day streak!"},

    // ---- The cat's room (buying shows its own pop-up, with Undo, on the Shop page)
    {EventType::ItemUnlocked, "New in the shop: {text}", nullptr},
    {EventType::SeasonStarted, "A new season track to fill", "fanfare", false, Celebration::Milestone,
     "{text} season!"},
    {EventType::SeasonTier, "Season tier {value}: {text}", "reward"},
    {EventType::ItemBought, nullptr, "reward"},
    {EventType::GiftFound, "Your cat found a present!", "reward"},
    {EventType::GiftOpened, "{text}", "fanfare", false, Celebration::Gift, "Mystery gift!"},
    {EventType::BoxOpened, "{text}", "fanfare", false, Celebration::Gift, "Mystery box!"},

    // ---- The pantry and the shop's extras (buying and using show their own pop-ups, with Undo, in the Shop)
    {EventType::PantryLow, "{value} meals left in the pantry", "notify", true},
    {EventType::Hungry, "The cat is hungry - the pantry is empty", "notify", true},
    {EventType::StreakRepaired, "Streak repaired: {value} days", "fanfare", false, Celebration::Milestone,
     "Streak back!"},
    {EventType::AwayStarted, "Away for {value} days - see you soon", nullptr},

    // ---- Weight
    {EventType::WeightMilestone, "{value} kg lost", "fanfare", false, Celebration::Milestone, "Milestone!"},
    {EventType::NewBestShape, "New best shape!", nullptr},
    {EventType::StageChanged, "Your cat's body is changing...", nullptr},
    {EventType::PlanWeekMet, "Plan week {value} done", "fanfare", false, Celebration::Milestone, "On target!"},
    {EventType::WeightLogged, nullptr, "reward"},

    // ---- Reminders (never during quiet hours, 22:00 - 09:00)
    {EventType::WaterDue, "Time to drink a glass of water", "notify", true},
    {EventType::VitaminDue, "Time for your {text}", "notify", true},
    {EventType::TaskDue, "Due now: {text}", "notify", true},
    {EventType::WeighInDue, "Time to weigh in", "notify", true},
    {EventType::ActivityDue, "Time to move - {value} min to go", "notify", true},

    // ---- Activity timer
    {EventType::ActivityStarted, nullptr, "start"},
    {EventType::ActivityLogged, "{text}: {value} min saved", "reward", false, Celebration::None, "", true},
    {EventType::ActivityDiscarded, "Activity discarded", nullptr},
    {EventType::ActivityTooShort, "Under a minute - not saved", nullptr},
    {EventType::ActivityCapped, "4 hours! Timer paused - finish when you're ready", "remind", true},

    // ---- Focus expedition
    {EventType::FocusStarted, "{text} - treasure in {value} min", nullptr},
    {EventType::FocusDone, "+{value} coins", "levelup", true, Celebration::LevelUp, "{text} found!"},
    {EventType::FocusFailed, "Expedition cut short - {text}", "sad"},
    {EventType::Checkpoint, "+{value} coins found on the way", "fanfare", true, Celebration::Milestone, "{text}!"},
    {EventType::ExtraMile, "+{value} coins - keep going", "fanfare", true, Celebration::Milestone, "{text}!"},
    {EventType::PersonalBest, "Longer than your best {text} ({value} min)", "perfect", true, Celebration::PerfectDay,
     "New personal best!"},
    {EventType::SouvenirFound, "{text}", "fanfare", true, Celebration::Gift, "Souvenir!"},

    // ---- Focus sessions (pomodoro): a round or break ending lights the screen and chimes
    {EventType::PomodoroFocusStarted, "Round {value} - focus time", "start", true},
    {EventType::PomodoroBreakStarted, "Break time - {value} min", "notify", true},
    {EventType::PomodoroSessionDone, "Focus session done - {value} rounds", "fanfare", true},
    // The session's expedition: bonuses are big and loud, so they're noticed
    {EventType::PomodoroRoundBonus, "{text}", "levelup", true, Celebration::LevelUp, "Round bonus!"},
    {EventType::PomodoroTaskBonus, "Task bonus  {text}", "reward"},
    {EventType::PomodoroStopped, "Focus session stopped - {text}", nullptr},
    {EventType::PomodoroSkipped, "Skipped - bonuses lost  {text}", "sad"},

    // ---- Everyday actions (the action itself already shows its own pop-up)
    {EventType::Drank, nullptr, "drink"},
    {EventType::PillTaken, nullptr, "pill"},
    {EventType::TaskDone, nullptr, "reward"},
};

// Replace every `placeholder` in `text` with `with`.
static void replace(std::string& text, const std::string& placeholder, const std::string& with) {
  for (size_t at = text.find(placeholder); at != std::string::npos; at = text.find(placeholder, at + with.size()))
    text.replace(at, placeholder.size(), with);
}

void show_notification(const pet::Event& event) {
  for (const Notification& n : kNotifications) {
    if (n.event != event.type) continue;
    std::string message = n.message ? n.message : "";
    replace(message, "{value}", std::to_string(event.value));
    replace(message, "{text}", event.text);
    if (event.type == EventType::StreakChest && !event.text.empty()) message += " and a " + event.text;
    std::string heading = n.heading;
    replace(heading, "{value}", std::to_string(event.value));
    replace(heading, "{text}", event.text);
    if (event.type == EventType::SeasonTier && event.value % pet::balance::kSeasonItemEvery == 0) {
      celebrate(Celebration::Gift, format("Season tier %d!", event.value), event.text, "fanfare", "", false);
    } else if (n.celebration == Celebration::Gift) { // the picture of what was inside (none: coins, or a souvenir)
      bool room_item = event.type == EventType::GiftOpened || event.type == EventType::BossLoot;
      celebrate(n.celebration, heading, message, n.sound, room_item ? item_sprite(event.value) : "", n.wake);
    } else if (n.celebration != Celebration::None) {
      bool knock_out = event.type == EventType::BossDefeated; // the boss beaten (value: its week)
      celebrate(n.celebration, heading, message, n.sound, knock_out ? boss_sprite(event.value, 1, 1) : "", n.wake);
    } else if (n.message && n.action)
      toast_action(message);
    else if (n.message)
      toast(message);
    if (n.sound && n.celebration == Celebration::None) sound(n.sound);
    if (n.wake) wake_screen();
    return;
  }
}

} // namespace ui
