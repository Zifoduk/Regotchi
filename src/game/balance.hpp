// Every tunable game-balance number lives here.
// Each value is explained in Documentation/Decisions.md; change both together.
// Code uses them as balance::kName (for example balance::kWaterGoalGlasses).
#pragma once
#include "game/economy.hpp"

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

// ---- Rewards: {xp, coins, boss damage, stars}. Each is one source's line in kSources (at the end of this file).
// Stars are scarce: only big wins pay them (Documentation/Economy/Overhaul_plan.md, section 2).
using Reward = Payout;
constexpr Reward kRewardGlass{5, 1, 5};
constexpr Reward kRewardBonusGlass{8, 2, 8}; // each glass past the goal (up to kWaterRewardExtra of them)
constexpr Reward kRewardVitamin{10, 2, 10};
constexpr Reward kRewardTask{15, 3, 15};
constexpr int kTaskRewardsPerDay = 8; // tasks past this many a day still count, but don't pay
constexpr Reward kRewardWeighIn{10, 2, 15};
constexpr Reward kRewardQuest{25, 10, 0};        // the easy and the medium quest of the day
constexpr Reward kRewardHardQuest{35, 10, 0, 1}; // the hard one pays a star (and more XP)
constexpr Reward kRewardChallenge{60, 60, 0, 2}; // the weekly challenge
constexpr Reward kRewardClearList{20, 10, 0};    // every task of the day done, with kClearListMinTasks or more
// The hydration combo: kWaterComboLength hourly water reminders in a row, each answered with a glass within
// kWaterIgnoredMin, pays once a day. A reminder left longer breaks the run; there is no penalty. XP and boss damage,
// no coins: the plan's 10 coins put Steady and Light over their coin targets (Decisions_to_review.md, D60).
constexpr Reward kRewardWaterCombo{10, 0, 10};
constexpr int kWaterComboLength = 4;
constexpr int kClearListMinTasks = 2;
constexpr int kOnTimeXpPercent = 50;  // a dose, a task or a weigh-in on time: + this % of its XP
constexpr int kOnTimeDoseMin = 30;    // a dose within this many minutes of its time (either side)
constexpr int kOnTimeWeighInMin = 60; // a weigh-in within the hour of its reminder (either side)
// The daily streak chest (opened when a day ends that kept the streak going): its coins grow with the streak, and
// the 7th day of each week of it also holds a treat.
constexpr int kChestCoins[] = {5, 5, 5, 10, 10, 10, 40}; // the 1st .. 7th day of each 7 days of the streak
// Streak milestones: the overall streak reaching kStreakMilestoneDays[i] pays kStreakMilestoneStars[i] stars.
constexpr int kStreakMilestoneDays[] = {7, 14, 30, 60, 100, 200, 365};
constexpr int kStreakMilestoneStars[] = {2, 3, 5, 8, 10, 15, 25};
constexpr Reward kRewardPerfectDay{40, 25, 40, 1};
constexpr Reward kRewardMilestone{50, 25, 0, 2}; // each whole kg lost
constexpr Reward kRewardFocus{30, 15, 25};
constexpr Reward kRewardBoss{100, 50, 0, 2};
constexpr Reward kRewardPlanWeek{40, 20, 30, 1}; // a plan week ending on target

constexpr int kXpPerLevelStep = 100; // level n -> n+1 costs 100 * n XP
constexpr int kStarEveryLevels = 5;  // levels pay no coins; every 5th level pays a star

// ---- Welcome back (Overhaul_plan.md, section 3.3): a comeback after days away is welcomed, never punished
constexpr int kRestedMaxDays = 5;      // each day before today without a check-in, up to this many, is a rested day
constexpr int kRestedXpPerDay = 20;    // each rested day gives up to this much bonus XP, today
constexpr int kRestedXpPercent = 50;   // until it is used up, habits pay + this % XP
constexpr int kWelcomeBackMinDays = 2; // with this many rested days, today's easy quest is the welcome-back one

// ---- Daily caps (past one, the action still counts for goals, quests and streaks; it only stops paying)
constexpr int kSoftCapCoins = 200;        // coins from habits a day; past it they pay half (not quests, Perfect Day...)
constexpr int kFocusRoundsPaidPerDay = 8; // focus rounds that pay their bonus
constexpr int kExtraMilesPaidPerDay = 4;  // expedition extra miles that pay

// ---- Streaks
constexpr int kGoalsForStreakDay = 3; // of 4 daily goals (water, vitamins, activity, tasks)
constexpr int kFreezeEveryDays = 7;   // earn a streak freeze every 7-day streak
constexpr int kMaxFreezes = 2;        // held at once, earned or bought
// Streak freezes for sale: each one bought in a month costs more; the price drops back on the 1st.
constexpr int kFreezePrices[] = {150, 300, 600};
constexpr int kFreezeLevel = 5; // the level that puts them in the shop
// Streak repair: buy a lost overall streak back the day after it was lost, once a month, for stars.
constexpr int kRepairStars = 5;         // stars, plus ...
constexpr int kRepairStarsPerDays = 10; // ... one more for every 10 days of the streak
constexpr int kRepairMinStreak = 3;     // a shorter streak isn't worth repairing (and isn't offered)

// ---- Weekly boss (features/boss.cpp): it adapts to how much damage your habits do in a week
constexpr int kBossMinHp = 300;       // the least HP a boss has (and a new player's first ones)
constexpr int kBossHpPercent = 60;    // HP = this % of the median damage of the last kBossWeeksAveraged weeks ...
constexpr int kBossWeeksAveraged = 3; // ... (the median ignores one unusual week)
constexpr int kBossTierPercent = 10;  // ... and + this % for each tier above 1
constexpr int kBossMaxTier = 3;       // each boss beaten raises the tier, each one that gets away lowers it
constexpr int kBossHealGoals = 2;     // a day with fewer daily goals met than this ...
constexpr int kBossHealPercent = 10;  // ... heals the boss this % of its HP (not while you are away)
constexpr int kBossLegendaryTier = 3; // from this tier, its loot is legendary while there is one to find
constexpr int kBossStarsPerTier = 1;  // beating it pays kRewardBoss, + this many stars per tier above 1

// ---- The featured stock (features/catalog.cpp, plan 5.3): each week kFeaturedItems entries still locked can be
// bought without their gate, at their price. Picked from the kFeaturedFrom locked entries nearest by level, so what
// is featured is a step ahead, not the end of the game.
constexpr int kFeaturedItems = 3;
constexpr int kFeaturedFrom = 9;

// ---- The catalogue: what each entry costs and what unlocks it, one line per entry of kCatalog
// (features/catalog.cpp), in the same order. A price of nothing = never sold: legendary items only come in mystery
// gifts or as boss loot, founder items only to founders. Every level from 2 to kLevelsThatUnlock puts something new
// in the shop (a test checks it).
struct CatalogRule {
  Price price;
  Requirement need;
};
constexpr int kLevelsThatUnlock = 30;
constexpr CatalogRule kCatalogRules[] = {
    // Room items
    {{80, 0}, {.level = 1}},                               // Round rug
    {{100, 0}, {.level = 2}},                              // Potted plant
    {{120, 0}, {.level = 3}},                              // Fish picture
    {{150, 0}, {.level = 4}},                              // Wall clock
    {{300, 0}, {.level = 5}},                              // Scratching post
    {{350, 0}, {.level = 6}},                              // Star rug
    {{400, 0}, {.level = 7}},                              // Moon poster
    {{450, 0}, {.level = 8}},                              // Fish bowl
    {{500, 0}, {.level = 10}},                             // Bunting
    {},                                                    // Golden fish (legendary)
    {},                                                    // Royal rug (legendary)
    {},                                                    // Rainbow lamp (legendary)
    {{250, 0}, {.level = 9}},                              // Cushion
    {{550, 0}, {.level = 15}},                             // Striped rug
    {{450, 0}, {.level = 12}},                             // Flower frame
    {{600, 0}, {.level = 16}},                             // Little shelf
    {{500, 0}, {.level = 13}},                             // Yarn basket
    {{800, 5}, {.level = 20}},                             // Cat tree
    {{750, 0}, {.level = 21}},                             // Star garland
    {{1000, 5}, {.level = 25, .bond_level = 5}},           // Aquarium
    {{1000, 5}, {.level = 28}},                            // Record player
    {{800, 0}, {.level = 22}},                             // Moon rug
    {{850, 0}, {.level = 23}},                             // Round mirror
    {{600, 0}, {.level = 17}},                             // Floor lamp
    {{900, 0}, {.level = 26}},                             // Treasure map
    {{1000, 0}, {.level = 15, .bosses = 5}},               // Trophy shelf
    {{650, 0}, {.level = 18}},                             // Cactus
    {{1100, 5}, {.level = 30, .stage = LifeStage::Adult}}, // Cloud rug
    {},                                                    // Crown cushion (legendary)
    {},                                                    // Neon fish (legendary)
    {},                                                    // Founder's plaque (founders only)
    {{950, 0}, {.level = 27}},                             // Paper lantern
    // Wallpapers
    {{400, 0}, {.level = 11}},                   // Striped wallpaper
    {{500, 0}, {.level = 14}},                   // Dotty wallpaper
    {{700, 0}, {.level = 19}},                   // Wood panels
    {{900, 0}, {.level = 24}},                   // Starry wallpaper
    {{1000, 0}, {.level = 29}},                  // Tiles
    {{0, 30}, {.level = 20, .best_streak = 30}}, // Night sky (stars only)
    // The pantry: food, treats and boosts (consumables)
    {{8, 0}, {.level = 1}},    // Kibble
    {{20, 0}, {.level = 3}},   // Fish dinner
    {{50, 0}, {.level = 8}},   // Feast
    {{25, 0}, {.level = 5}},   // Catnip
    {{15, 0}, {.level = 5}},   // Sardine
    {{40, 0}, {.level = 6}},   // Ball of yarn
    {{60, 0}, {.level = 10}},  // Focus tea
    {{100, 0}, {.level = 10}}, // Boss bait
    {{80, 0}, {.level = 12}},  // Lucky charm
    // Wearables: from a young cat, and a bond level ("it only wears it once it trusts you")
    {{200, 0}, {.level = 6, .bond_level = 1, .stage = LifeStage::Young}},   // Red collar
    {{250, 0}, {.level = 8, .bond_level = 2, .stage = LifeStage::Young}},   // Pink bow
    {{300, 0}, {.level = 9, .bond_level = 2, .stage = LifeStage::Young}},   // Bandana
    {{450, 0}, {.level = 12, .bond_level = 3, .stage = LifeStage::Young}},  // Party hat
    {{500, 0}, {.level = 14, .bond_level = 3, .stage = LifeStage::Young}},  // Round glasses
    {{600, 0}, {.level = 16, .bond_level = 4, .stage = LifeStage::Young}},  // Bell collar
    {{400, 10}, {.level = 20, .bond_level = 5, .stage = LifeStage::Young}}, // Beret
    {{300, 15}, {.level = 24, .bond_level = 6, .stage = LifeStage::Young}}, // Sunglasses
    {{0, 40}, {.level = 30, .bond_level = 8, .stage = LifeStage::Young}},   // Hero cape (stars only)
    {},                                                                     // Little crown (legendary)
    {{0, 20}, {.level = 30, .stage = LifeStage::Elder}},                    // Wise scarf (the elder's outfit)
    {},                                                                     // Founder's scarf (founders only)
    // Fur colours: stars only, for a grown cat
    {{0, 20}, {.level = 15, .stage = LifeStage::Adult}},                 // Ginger coat
    {{0, 25}, {.level = 18, .stage = LifeStage::Adult}},                 // Grey coat
    {{0, 30}, {.level = 22, .stage = LifeStage::Adult}},                 // Cream coat
    {{0, 40}, {.level = 26, .stage = LifeStage::Adult}},                 // Night coat
    {{0, 80}, {.level = 30, .stage = LifeStage::Adult, .trophies = 30}}, // Golden coat
    // Scenes: a whole room for Home, stars only; the last ones for a grown cat
    {{0, 40}, {.level = 15}},                             // Garden
    {{0, 70}, {.level = 25, .stage = LifeStage::Adult}},  // Cosy bedroom
    {{0, 100}, {.level = 30, .stage = LifeStage::Adult}}, // Attic hideout
    {{0, 150}, {.level = 40, .stage = LifeStage::Elder}}, // Castle hall
    // Upgrades: about twice their base's price; the base must be owned first (features/catalog.cpp, kUpgrades)
    {{200, 0}, {.level = 10}}, // Leafy plant (Potted plant 100)
    {{400, 0}, {.level = 18}}, // Flowering plant (Leafy plant 200)
    {{300, 0}, {.level = 11}}, // Cuckoo clock (Wall clock 150)
    {{600, 5}, {.level = 14}}, // Scratch tower (Scratching post 300)
    {{900, 5}, {.level = 19}}, // Castle bowl (Fish bowl 450)
    // Expedition routes: a second trip for an activity type, once enough treasures were found
    {{300, 5}, {.level = 12, .treasures = 10}}, // Beach walk (walks)
    {{300, 5}, {.level = 14, .treasures = 15}}, // Titan's tower (weights)
    {{300, 5}, {.level = 16, .treasures = 20}}, // Street party (dance)
    {{300, 5}, {.level = 18, .treasures = 25}}, // Sky voyage (other)
    // Trait items: worn by a cat with that personality (features/traits.cpp)
    {{300, 10}, {.level = 10, .stage = LifeStage::Young, .trait = Trait::Athletic}}, // Sweatband
    {{300, 10}, {.level = 10, .stage = LifeStage::Young, .trait = Trait::Tidy}},     // Bow tie
    {{300, 10}, {.level = 10, .stage = LifeStage::Young, .trait = Trait::Studious}}, // Reading glasses
    {{300, 10}, {.level = 10, .stage = LifeStage::Young, .trait = Trait::Splashy}},  // Swim goggles
    // Season items: the tracks' (never sold), then each season's rug (sold only in its season)
    {},
    {},
    {}, // Snowfall: snow globe, snowflakes, woolly hat
    {},
    {},
    {}, // Blossom: blossom branch, tulips, flower crown
    {},
    {},
    {}, // Sunshine: beach ball, sun poster, sun hat
    {},
    {},
    {}, // Seaside: shell frame, sandcastle, sailor collar
    {},
    {},
    {}, // Harvest: pumpkin, autumn leaves, autumn scarf
    {},
    {},
    {},                       // Starlight: star lantern, pile of gifts, antlers
    {{600, 0}, {.level = 8}}, // Snowy rug
    {{600, 0}, {.level = 8}}, // Blossom rug
    {{600, 0}, {.level = 8}}, // Sunny rug
    {{600, 0}, {.level = 8}}, // Wavy rug
    {{600, 0}, {.level = 8}}, // Harvest rug
    {{600, 0}, {.level = 8}}, // Starlight rug
    // The elder's portrait: for an elder cat (day 180), coins and stars, like the Beret
    {{800, 20}, {.level = 30, .stage = LifeStage::Elder}}, // Elder portrait
};

// ---- The pantry (light upkeep): the cat eats one meal a day, by itself, from the pantry
constexpr int kMealMinute = 7 * 60;     // it eats at the first wake from 07:00
constexpr int kStartKibble = 7;         // a new cat comes with a week of kibble
constexpr int kPantryLowMeals = 2;      // a reminder when this many meals are left
constexpr int kHungryMoodPenalty = 15;  // the mood stat while the pantry was empty at mealtime and it hasn't eaten
constexpr int kSpecialMealMood = 10;    // a fish dinner or a feast: + this to the mood stat that day
constexpr int kFeastDamagePercent = 10; // a feast: + this % boss damage that day
// Treats: one use each, any number a day
constexpr int kCatnipBond = 5;
constexpr int kSardineMood = 10;
constexpr int kYarnBond = 10; // a whole day of pets' worth of bond
// Boosts: one a day
constexpr int kFocusTeaXpPercent = 25;     // + this % XP from focus-session rounds and tasks today
constexpr int kBossBaitDamagePercent = 20; // + this % boss damage today
constexpr int kLuckyCharmGiftPercent = 15; // + this to each gift chance today

// ---- Quest rerolls: swap one of today's quests (not a done one) for another
constexpr int kRerollPrices[] = {20, 40, 80}; // the 1st, 2nd and 3rd reroll of a day; no more after that
constexpr int kRerollLevel = 5;

// ---- The weekly challenge (features/challenge.cpp): one harder goal a week, Monday to Sunday (kRewardChallenge)
constexpr int kChallengeRerollPrice = 50; // one swap a week
constexpr int kChallengeActiveMinutes = 150;
constexpr int kChallengeGlassesBeforeNoon = 21; // 3 a day
constexpr int kChallengeDaysDosesOnTime = 5;
constexpr int kChallengeFocusRounds = 6;
constexpr int kChallengePerfectDays = 3;
constexpr int kChallengeTasks = 15;
constexpr int kChallengeWaterDays = 6;
constexpr int kChallengeActivities = 5;
// The hard quests
constexpr int kHardQuestDoseMin = 15;         // every dose within this many minutes of its time
constexpr int kHardQuestWaterByMin = 17 * 60; // the water goal by 17:00
constexpr int kHardQuestClearTasks = 4;       // clear a list of this many tasks or more
constexpr int kHardQuestMoveMinutes = 60;

// ---- Mystery boxes: a random entry from the catalogue (one you could buy now, or one never sold)
constexpr Price kBoxPriceCoins = {150, 0};
constexpr Price kBoxPriceStars = {0, 10};
constexpr int kBoxLevel = 10;
constexpr int kBoxRarePercent = 40; // what a box holds: rare 40 %, legendary 10 %, otherwise common
constexpr int kBoxLegendaryPercent = 10;

// ---- Away mode: food, quests and streaks pause (holidays, sick days)
constexpr int kAwayDaysPerYear = 14;

// ---- Trophies (features/trophies.cpp): 80 of them, for real achievements; each pays once, by its tier
constexpr Reward kTrophyRewards[] = {
    {20, 0, 0, 1},   // bronze
    {40, 0, 0, 2},   // silver
    {80, 0, 0, 5},   // gold
    {150, 0, 0, 15}, // platinum
};

// ---- Mystery gifts: the cat finds a wrapped present now and then, after a quest is done
constexpr int kGiftChancePercent = 30; // each quest done has this chance of bringing a gift ...
constexpr int kMaxGiftsPerDay = 1;     // ... but no more than this many a day
constexpr int kGiftRarePercent = 25;   // what a gift holds: rare 25 %, legendary 5 %, otherwise common
constexpr int kGiftLegendaryPercent = 5;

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
constexpr int kBondGreetLevel = 3;   // from this bond level the cat greets you when you wake the screen
constexpr int kBondPresentLevel = 5; // ... and from this one it brings you a present every Sunday
constexpr int kBondFollowLevel = 7;  // ... from this one it follows a finger held on Home
constexpr int kBondDanceLevel = 10;  // ... and from this one, left alone on Home a moment, it does a happy dance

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
constexpr int kExpeditionsPerType = 2;          // each type's first expedition, and a route to buy (Kind::Route)

// ---- Seasons (features/seasons.cpp): six a year, two calendar months each. A track of tiers fills from the XP
// earned anyway; each tier pays something.
constexpr int kSeasonsPerYear = 6;
constexpr int kSeasonTiers = 30;
constexpr int kSeasonTierXp = 700;             // XP a tier (Steady fills the track in about 50 of a season's 61 days)
constexpr int kSeasonItemEvery = 10;           // tiers 10, 20 and 30 give the season's three items
constexpr Reward kSeasonTierHit{0, 0, 40};     // most tiers: the cat lands a hit on the boss
constexpr Reward kSeasonTierStar{0, 0, 0, 1};  // every 3rd tier
constexpr Reward kSeasonTierStars{0, 0, 0, 2}; // tiers 5, 15 and 25
constexpr Reward kSeasonItemOwned{0, 0, 0, 3}; // an item tier whose item is already owned
constexpr int kSeasonBoxAfter = 2;             // a season's items are in gifts and boxes from two seasons later

// ---- Personality (features/traits.cpp): what the cat becomes from your habits of the last month
constexpr int kTraitWindowDays = 30;    // the days looked at, today included
constexpr int kTraitDaysNeeded = 18;    // a trait needs its habit on this many of them
constexpr int kTraitTidyTasks = 3;      // tidy: this many tasks done in a day
constexpr int kTraitStudiousRounds = 2; // studious: this many focus rounds in a day
// (athletic: the activity goal met; splashy: the water goal met)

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
constexpr Reward kRewardPomodoroTask{5, 2, 5};    // a session task ticked off in a focus round (or its check-in)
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

// ---- Updates (from the memory card, or downloaded over Wi-Fi)
constexpr int kUpdateMinBattery = 30; // percent: below this (and not on USB power) an update isn't offered or fetched
constexpr int kUpdateCheckEveryHours = 24;  // how often the device asks its update server for a new update
constexpr int kUpdateFirstCheckMinutes = 2; // the first check after start-up: once Wi-Fi is up and the clock is set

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
// The days kept in the save and in memory: the longest look-back of a rule (30 days: the personality traits, the
// Never Late trophy) and a few spare. Older days are in the lifetime totals, and in the day archive on the card.
constexpr int kKeepDays = 35;

// ---- Every way to earn (src/game/economy.hpp): what each source pays, and how many times a day.
// A cap of 0 means no cap here: the feature limits it (glasses by the water goal, one weigh-in a day...).
constexpr SourceRule kSources[] = {
    // source, its name in the save, what it pays each time, times a day it pays (0 = no cap here), soft-capped
    {Source::Glass, "glass", kRewardGlass, 0, true},                  // up to the water goal (water.cpp)
    {Source::BonusGlass, "bonus_glass", kRewardBonusGlass, 0, true},  // kWaterRewardExtra past the goal (water.cpp)
    {Source::Vitamin, "vitamin", kRewardVitamin, 0, true},            // once per dose
    {Source::Task, "task", kRewardTask, kTaskRewardsPerDay, true},    //
    {Source::WeighIn, "weigh_in", kRewardWeighIn, 0, true},           // once a day (weight.cpp)
    {Source::WeightMilestone, "kg_lost", kRewardMilestone, 0, false}, // once per kg
    {Source::Activity, "activity", {}, 0, true},                      // XP per minute, up to kActivityXpDailyCap
    {Source::Checkpoint, "checkpoint", kRewardCheckpoint, 0, true},   //
    {Source::Treasure, "treasure", kRewardFocus, 0, true},            //
    {Source::ExtraMile, "extra_mile", kRewardExtraMile, kExtraMilesPaidPerDay, true},
    {Source::PersonalBest, "best", kRewardPersonalBest, 0, true},
    {Source::FocusRound, "focus_round", kRewardPomodoroRound, kFocusRoundsPaidPerDay, true},
    {Source::FocusTask, "focus_task", kRewardPomodoroTask, 0, true},
    {Source::FocusSkip, "focus_skip", -kPomodoroSkipPenalty, 0, false}, // a penalty: it pays less than nothing
    {Source::Quest, "quest", kRewardQuest, 0, false},                   // 3 a day
    {Source::PerfectDay, "perfect_day", kRewardPerfectDay, 0, false},   //
    {Source::PlanWeek, "plan_week", kRewardPlanWeek, 0, false},         //
    {Source::Boss, "boss", kRewardBoss, 0, false},                      // once a week
    {Source::LevelUp, "level_up", {}, 0, false},                        // a star every kStarEveryLevels levels
    {Source::HardQuest, "hard_quest", kRewardHardQuest, 0, false},      // 1 a day
    {Source::Challenge, "challenge", kRewardChallenge, 0, false},       // once a week
    {Source::ClearList, "clear_list", kRewardClearList, 1, false},      //
    {Source::OnTime, "on_time", {}, 0, false},                          // + kOnTimeXpPercent of the source's XP
    {Source::StreakChest, "streak_chest", {}, 1, false},                // kChestCoins
    {Source::StreakMilestone, "streak_milestone", {}, 0, false},        // kStreakMilestoneStars
    {Source::Trophy, "trophy", {}, 0, false},                           // kTrophyRewards
    {Source::SeasonTier, "season_tier", {}, 0, false},                  // what each tier pays: features/seasons.cpp
    {Source::WaterCombo, "water_combo", kRewardWaterCombo, 1, false},   // water.cpp
};
static_assert(sizeof(kSources) / sizeof(kSources[0]) == kSourceCount, "every Source needs a line in kSources");
constexpr bool sources_in_order() {
  for (int i = 0; i < kSourceCount; i++)
    if ((int)kSources[i].source != i) return false;
  return true;
}
static_assert(sources_in_order(), "kSources must list the sources in the order of enum Source");

} // namespace pet::balance
