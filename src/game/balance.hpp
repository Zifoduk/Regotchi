// Every tunable game-balance number lives here.
// Each value is explained in Documentation/Decisions.md; change both together.
// Code uses them as balance::kName (for example balance::kWaterGoalGlasses).
#pragma once

namespace pet::balance {

// ---- Time
constexpr int kDayStartHour = 4;     // a "day" runs 04:00 -> 04:00, so late nights count
constexpr int kNightStartMin = 23 * 60;
constexpr int kNightEndMin = 7 * 60;

// ---- Water
constexpr int kWaterGoalGlasses = 8;          // 8 x 250 ml = 2 litres
constexpr int kWaterRampStartMin = 8 * 60;    // expected intake ramps up 08:00 ...
constexpr int kWaterRampEndMin = 21 * 60;     // ... to the full goal by 21:00
constexpr int kWaterRewardExtra = 4;          // glasses past the goal that still earn rewards

// ---- Activity (only counted by timing it live)
constexpr int kActivityGoalMin = 30;          // active minutes per day
constexpr int kActivityMinMinutes = 1;        // shorter sessions are not saved
constexpr int kActivityMaxMinutes = 240;      // a session auto-pauses at 4 h
constexpr int kActivityAutoFinishPausedMin = 30;  // a forgotten pause finishes the session
constexpr int kActivityXpPerMinute = 1;
constexpr int kActivityMinutesPerCoin = 5;
constexpr int kActivityDamagePerMinute = 1;
constexpr int kActivityXpDailyCap = 90;       // activity XP per day stops here

// ---- Vitamins
constexpr int kVitaminGraceMin = 120;         // a dose counts as missed 2 h after its time
constexpr int kHealthPerMissedDose = 20;      // health lost per missed dose (last 7 days)
constexpr int kDefaultVitaminMin = 9 * 60;

// ---- Weight
constexpr float kDefaultGoalFraction = 0.90f; // default goal = 90 % of the first weigh-in
constexpr int kWeighInIntervalDays = 7;       // a weigh-in is required at least weekly
constexpr int kWeighInReminderMin = 8 * 60;
constexpr float kOverduePenalty = 0.85f;      // all stats x0.85 while a weigh-in is overdue
constexpr float kMilestoneKg = 1.0f;          // a reward for every kg of 7-day average lost
constexpr int kBodyStages = 5;                // 0 = starting shape ... 4 = goal reached

// ---- Weight-loss plan
constexpr float kDefaultPaceKgWeek = 0.5f;
constexpr float kMinPaceKgWeek = 0.1f;
constexpr float kMaxPaceFraction = 0.01f;     // never plan faster than 1 % of body weight a week
constexpr float kPlanToleranceKg = 0.3f;      // within this of the plan line counts as on track

// ---- Mood thresholds (0-100 stats)
constexpr int kSickHealth = 40;
constexpr int kSadAverage = 40;
constexpr int kSadMinimum = 15;
constexpr int kHappyAverage = 75;

// ---- Rewards: {xp, coins, boss damage}
struct Reward { int xp, coins, damage; };
constexpr Reward kRewardGlass{5, 1, 5};
constexpr Reward kRewardVitamin{10, 2, 10};
constexpr Reward kRewardTask{15, 3, 15};
constexpr Reward kRewardWeighIn{10, 2, 15};
constexpr Reward kRewardQuest{25, 10, 0};
constexpr Reward kRewardPerfectDay{50, 0, 40};   // plus the day's coins again (double coins)
constexpr Reward kRewardMilestone{50, 25, 0};
constexpr Reward kRewardFocus{30, 15, 25};
constexpr Reward kRewardBoss{100, 50, 0};
constexpr Reward kRewardPlanWeek{40, 20, 30};  // a plan week ending on target

constexpr int kXpPerLevelStep = 100;   // level n -> n+1 costs 100 * n XP
constexpr int kCoinsPerLevel = 20;     // level-up bonus = 20 * new level

// ---- Streaks
constexpr int kGoalsForStreakDay = 3;  // of 4 daily goals (water, vitamins, activity, tasks)
constexpr int kFreezeEveryDays = 7;    // earn a streak freeze every 7-day streak
constexpr int kMaxFreezes = 2;

// ---- Weekly boss
constexpr int kBossHp = 500;

// ---- Bond
constexpr int kBondPerPet = 1;
constexpr int kMaxPetsPerDay = 10;     // only the first 10 pets a day add bond
constexpr int kBondPerCheckIn = 2;
constexpr int kBondPerLevel = 50;

// ---- Focus expedition
constexpr int kFocusMinutes = 25;  // default; changeable in Settings

// ---- Alarm
constexpr int kSnoozeMinutes = 9;
constexpr int kAlarmRingMaxMin = 10;   // stops ringing by itself after 10 minutes

// ---- Life stages (days since adoption)
constexpr int kKittenDays = 7;
constexpr int kYoungDays = 30;
constexpr int kAdultDays = 180;

// ---- Tasks
constexpr int kMaxTasksShown = 4;  // plus the "+ New task" button

// ---- Settings ranges
constexpr int kWaterGoalMin = 4, kWaterGoalMax = 16;
constexpr int kActivityGoalMinSetting = 10, kActivityGoalMaxSetting = 120, kActivityGoalStep = 5;
constexpr int kVitaminStepMin = 15;
constexpr int kFocusMinSetting = 5, kFocusMaxSetting = 60, kFocusStep = 5;
constexpr int kBrightnessLevels = 4;
constexpr int kVolumeStep = 10;

// ---- History kept on the device
constexpr int kKeepDays = 60;

}  // namespace pet::balance
