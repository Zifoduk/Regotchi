// Every tunable game-balance number lives here.
// Each value is explained in Documentation/Decisions.md; change both together.
// Code uses them as balance::kName (for example balance::kWaterGoalGlasses).
#pragma once

namespace pet::balance {

// ---- Time
constexpr int kDayStartHour = 4; // a "day" runs 04:00 -> 04:00, so late nights count
constexpr int kNightStartMin = 23 * 60;
constexpr int kNightEndMin = 7 * 60;
constexpr int kQuietStartMin = 22 * 60; // quiet hours 22:00 -> 09:00: no reminders and no sound but the alarm
constexpr int kQuietEndMin = 9 * 60;

// ---- Water
constexpr int kWaterGoalGlasses = 8;           // 8 x 250 ml = 2 litres
constexpr int kWaterRampStartMin = 8 * 60;     // expected intake ramps up 08:00 ...
constexpr int kWaterRampEndMin = 21 * 60;      // ... to the full goal by 21:00
constexpr int kWaterRewardExtra = 4;           // glasses past the goal that earn the bonus reward
constexpr int kWaterReminderStartMin = 9 * 60; // a reminder on every hour from 09:00 until the goal is met
constexpr int kWaterIgnoredMin = 15;           // no glass this long after a reminder: the cat is thirsty

// ---- Activity (only counted by timing it live)
constexpr int kActivityGoalMin = 30;             // active minutes per day
constexpr int kActivityMinMinutes = 1;           // shorter sessions are not saved
constexpr int kActivityMaxMinutes = 240;         // a session auto-pauses at 4 h
constexpr int kActivityAutoFinishPausedMin = 30; // a forgotten pause finishes the session
constexpr int kActivityXpPerMinute = 1;
constexpr int kActivityMinutesPerCoin = 5;
constexpr int kActivityDamagePerMinute = 1;
constexpr int kActivityXpDailyCap = 90;              // activity XP per day stops here
constexpr int kDefaultActivityReminderMin = 18 * 60; // reminder if the goal isn't met yet; changeable in Settings
constexpr int kActivityIgnoredMin = 60; // no timer running this long after the reminder: the cat is restless

// ---- Vitamins
constexpr int kVitaminGraceMin = 120;    // a dose counts as missed 2 h after its time
constexpr int kHealthPerMissedDose = 20; // health lost per missed dose (last 7 days)
constexpr int kDefaultVitaminMin = 9 * 60;
constexpr int kVitaminIgnoredMin = 60; // a dose untaken this long after its reminder: the cat feels unwell

// ---- Weight
constexpr float kDefaultGoalFraction = 0.90f; // default goal = 90 % of the first weigh-in
constexpr int kWeighInIntervalDays = 7;       // a weigh-in is required at least weekly
constexpr int kWeighInReminderMin = 9 * 60;   // daily reminder (default; changeable in Settings)
constexpr int kWeighInIgnoredMin = 60;        // not weighed this long after the reminder: the cat feels heavy
constexpr float kOverduePenalty = 0.85f;      // all stats x0.85 while a weigh-in is overdue
constexpr float kMilestoneKg = 1.0f;          // a reward for every kg of 7-day average lost
constexpr int kBodyStages = 5;                // 0 = starting shape ... 4 = goal reached

// ---- Weight-loss plan
constexpr float kDefaultPaceKgWeek = 0.5f;
constexpr float kMinPaceKgWeek = 0.1f;
constexpr float kMaxPaceFraction = 0.01f; // never plan faster than 1 % of body weight a week
constexpr float kPlanToleranceKg = 0.3f;  // within this of the plan line counts as on track
constexpr int kTrendDays = 21;            // the trend is fitted to the weigh-ins of the last 3 weeks
constexpr int kTrendMinSpanDays = 7;      // ...and needs weigh-ins at least a week apart

// ---- Mood thresholds (0-100 stats)
constexpr int kSickHealth = 40;
constexpr int kSadAverage = 40;
constexpr int kSadMinimum = 15;
constexpr int kHappyAverage = 75;
constexpr int kMoodPerPet = 5;        // each stroke today adds this to the mood stat ...
constexpr int kMoodMaxAffection = 20; // ... up to this much

// ---- Rewards: {xp, coins, boss damage}
struct Reward {
  int xp, coins, damage;
};
constexpr Reward kRewardGlass{5, 1, 5};
constexpr Reward kRewardBonusGlass{8, 2, 8}; // each glass past the goal (up to kWaterRewardExtra of them)
constexpr Reward kRewardVitamin{10, 2, 10};
constexpr Reward kRewardTask{15, 3, 15};
constexpr Reward kRewardWeighIn{10, 2, 15};
constexpr Reward kRewardQuest{25, 10, 0};
constexpr Reward kRewardPerfectDay{50, 0, 40}; // plus the day's coins again (double coins)
constexpr Reward kRewardMilestone{50, 25, 0};
constexpr Reward kRewardFocus{30, 15, 25};
constexpr Reward kRewardBoss{100, 50, 0};
constexpr Reward kRewardPlanWeek{40, 20, 30}; // a plan week ending on target

constexpr int kXpPerLevelStep = 100; // level n -> n+1 costs 100 * n XP
constexpr int kCoinsPerLevel = 20;   // level-up bonus = 20 * new level

// ---- Streaks
constexpr int kGoalsForStreakDay = 3; // of 4 daily goals (water, vitamins, activity, tasks)
constexpr int kFreezeEveryDays = 7;   // earn a streak freeze every 7-day streak
constexpr int kMaxFreezes = 2;

// ---- Weekly boss
constexpr int kBossHp = 500;

// ---- The cat's room: shop prices and level unlocks, one line per item in kRoomItems (features/room.cpp), same
// order. coins 0 = never sold: only found in mystery gifts or dropped by a beaten boss.
struct ItemPrice {
  int coins, level; // the price, and the level that puts it in the shop
};
constexpr ItemPrice kItemPrices[] = {
    {80, 1},   // Round rug
    {100, 2},  // Potted plant
    {120, 3},  // Fish picture
    {150, 4},  // Wall clock
    {300, 5},  // Scratching post
    {350, 6},  // Star rug
    {400, 7},  // Moon poster
    {450, 8},  // Fish bowl
    {500, 10}, // Bunting
    {0, 0},    // Golden fish (legendary)
    {0, 0},    // Royal rug (legendary)
    {0, 0},    // Rainbow lamp (legendary)
};

// ---- Mystery gifts: the cat finds a wrapped present now and then, after a quest is done
constexpr int kGiftChancePercent = 30; // each quest done has this chance of bringing a gift ...
constexpr int kMaxGiftsPerDay = 1;     // ... but no more than this many a day
constexpr int kGiftRarePercent = 25;   // what a gift holds: rare 25 %, legendary 5 %, otherwise common
constexpr int kGiftLegendaryPercent = 5;
constexpr int kGiftCoins = 60; // what a gift holds once every item is owned

// ---- Daily ceremonies (the first time the screen wakes in each part of the day)
constexpr int kMorningCardStartMin = 7 * 60; // morning card: today's quests, from 07:00 ...
constexpr int kWrapUpStartMin = 21 * 60;     // ... until 21:00; then the evening wrap-up until the day ends
constexpr int kReportCardWeekday = 6;        // on Sundays (0 = Monday) the week's report card replaces the wrap-up
constexpr int kGradeAPercent = 85;           // share of the week's daily goals met for each grade; below C is a D
constexpr int kGradeBPercent = 70;
constexpr int kGradeCPercent = 50;

// ---- Bond
constexpr int kBondPerPet = 1;
constexpr int kMaxPetsPerDay = 10; // only the first 10 pets a day add bond
constexpr int kBondPerCheckIn = 2;
constexpr int kBondPerLevel = 50;

// ---- Focus expedition
constexpr int kFocusMinutes = 25; // default; changeable in Settings
// Each activity type has its own expedition (features/focus.cpp): checkpoints on the way, a treasure at the end of
// the trip (kRewardFocus), then extra miles for as long as you keep going.
constexpr int kCheckpointMinutesWalk = 15;   // a walk's checkpoints come every 15 minutes of exercise ...
constexpr int kCheckpointMinutes = 10;       // ... the other types' every 10
constexpr int kMaxCheckpoints = 6;           // names each theme has (a 60 min trip has at most 5 before the treasure)
constexpr Reward kRewardCheckpoint{8, 3, 5}; // each checkpoint before the treasure; kept if you finish early
constexpr int kExtraMileMinutes = 15;        // after the treasure, an extra mile every 15 minutes of exercise
constexpr Reward kRewardExtraMile{10, 4, 5};
constexpr int kPersonalBestMinMinutes = 10;     // beating a best only counts once that best is this long
constexpr Reward kRewardPersonalBest{20, 8, 0}; // the longest session yet of that activity type
constexpr int kSouvenirsPerTheme = 6;           // one comes home with each treasure, the next one not found yet
constexpr Reward kRewardSouvenirRepeat{0, 10, 0}; // a treasure found once all of the theme's souvenirs are found

// ---- Focus sessions (a pomodoro timer): the defaults, all changeable on the Focus page
constexpr int kPomodoroFocusMin = 25;
constexpr int kPomodoroBreakMin = 5;
constexpr int kPomodoroLongBreakMin = 15;
constexpr int kPomodoroLongBreakEvery = 4;     // rounds
constexpr int kPomodoroRounds = 4;             // in a session
constexpr int kPomodoroMaxTasks = 8;           // tasks picked for one session (they fit the Focus page's short list)
constexpr int kPomodoroContinueRounds = 1;     // rounds a tap on Continue adds when a round ends ...
constexpr int kPomodoroContinueHoldRounds = 2; // ... and a hold
constexpr int kPomodoroSessionRoundsMax = 24;  // Continue can't make a session longer than this
// The session's expedition: bonuses on top of the usual rewards, only with focus rounds this long or longer.
constexpr int kPomodoroBonusMinMinutes = 15;
constexpr Reward kRewardPomodoroRound{20, 8, 10}; // a focus round run to the end
constexpr Reward kRewardPomodoroTask{10, 4, 5};   // a session task ticked off in a focus round (or its check-in)
constexpr Reward kPomodoroSkipPenalty{15, 6, 0};  // skipping a focus round: lost on top of all bonuses so far

// ---- Alarm
constexpr int kSnoozeMinutes = 9;
constexpr int kAlarmRingMaxMin = 10; // stops ringing by itself after 10 minutes

// ---- Life stages (days since adoption)
constexpr int kKittenDays = 7;
constexpr int kYoungDays = 30;
constexpr int kAdultDays = 180;

// ---- Tasks
constexpr int kMaxTasksListed = 20; // rows the Tasks page's scrolling list can hold
constexpr int kTaskIgnoredMin = 15; // an open task this long past its time flashes red

// ---- Settings ranges
constexpr int kWaterGoalMin = 4, kWaterGoalMax = 16;
constexpr int kActivityGoalMinSetting = 10, kActivityGoalMaxSetting = 120, kActivityGoalStep = 5;
constexpr int kVitaminStepMin = 15;
constexpr int kReminderStepMin = 15; // weigh-in and activity reminder times
constexpr int kFocusMinSetting = 5, kFocusMaxSetting = 60, kFocusStep = 5;
constexpr int kPomodoroFocusMinSetting = 5, kPomodoroFocusMaxSetting = 90, kPomodoroFocusStep = 5;
constexpr int kPomodoroBreakMaxSetting = 30, kPomodoroBreakStep = 1;         // 0 = no short breaks
constexpr int kPomodoroLongBreakMaxSetting = 60, kPomodoroLongBreakStep = 5; // 0 = no long breaks
constexpr int kPomodoroLongBreakEveryMin = 2, kPomodoroLongBreakEveryMax = 8;
constexpr int kPomodoroRoundsMaxSetting = 12; // 0 = until stopped
constexpr int kBrightnessLevels = 4;
constexpr int kVolumeStep = 10;

// ---- Screen (AMOLED burn-in and power)
constexpr int kScreenDimAfterSec = 20;   // untouched this long: dim, and show the always-on face
constexpr int kScreenHomeAfterSec = 60;  // untouched this long: go back to Home
constexpr int kScreenOffAfterMin = 10;   // untouched this long at night: the panel goes fully off
constexpr int kScreenDimLevelDay = 70;   // brightness (of 255) while dimmed by day ...
constexpr int kScreenDimLevelNight = 4;  // ... and in quiet hours (4 is about 2% on the panel; 1 is the lowest)
constexpr int kScreenDimFocusBoost = 13; // added to those during a focus session (5% of 255), so the sign reads
constexpr int kPixelShiftPx = 3;         // the dimmed screen moves up to this far from centre ...
constexpr int kPixelShiftEveryMin = 1;   // ... one step this often, so no pixel shows the same thing all day
constexpr int kDefaultBrightness = 3;    // Settings > Brightness for a new game (of kBrightnessLevels)

// ---- History kept on the device
constexpr int kKeepDays = 60;

} // namespace pet::balance
