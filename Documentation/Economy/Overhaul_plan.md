# Economy overhaul plan

**Status:** draft for review. Nothing here is built yet. [Current_system.md](Current_system.md) describes what
exists and what goes wrong with it.

**Comes after the groundwork.** The board's PSRAM is almost full and its save partition is 64 KB, so the art,
history and save this plan adds go on the microSD card. [Storage_and_speed_plan.md](../Storage_and_speed_plan.md)
does that first, and sets the memory and drawing-speed budgets every phase here must meet.

**Decisions so far**

| Question | Answer |
| :--- | :--- |
| How long the long game lasts | About 6 months of meaningful unlocks for a committed player, then seasons keep it going |
| Cost of neglect | Light upkeep: the cat needs feeding. Missing it lowers mood a little; it never touches health or streaks |
| Currencies | Coins for everyday buying, and **stars**, a scarce currency earned only from big wins |
| Existing saves | A fresh start: a new cat and no history, but the device settings are kept. The old save is kept as the backup file |
| Feeding | Both: the pantry feeds kibble by itself; serving a special meal by hand gives its perk |
| Wearables | Overlays: one sprite per item, drawn at the cat's head or neck anchor in each pose |
| Weekly boss | Adaptive HP from your own recent weeks, with tiers that climb as you keep winning |
| Real-life reward jar | Later: in the plan, not in the first build |
| Code | A full economy module: one table of reward sources, one wallet, one catalogue, one kind of unlock rule |
| Hardware | A 64 GB microSD card, always in the device. All new art goes in the asset pack on the card, never in the firmware. Every phase meets the budgets in Storage_and_speed_plan.md |
| Next step | You review this plan before any code is touched |

---

## 1. Goals

1. **Rewarding.** Every reward leads somewhere you can see: the room, the cat, the device, a collection. Nothing
   just piles up.
2. **Challenging.** The big things are earned by consistency, not by volume: streaks, beaten bosses, trophies and
   bond open them, not only coins.
3. **A reason to come back.** Something new each day (food, the presents, quests), each week (the boss, the rotating
   stock, the weekly challenge) and each season. A comeback after a break is welcomed, never punished.
4. **No inflation.** Income is flat over time (it does not grow with level), and what you can spend it on keeps
   pace for about 6 months. After that, sinks you can buy again and again and the seasons take over.
5. **Can't be gamed.** Every reward has a daily cap, and an undo takes back exactly what was given, including
   levels.
6. **Easy to extend.** A new reward source, item, currency use or gate is one table line plus its rule.
7. **Kind.** Upkeep is light, there is an away mode, and nothing ever takes away health, streaks or something you own.

---

## 2. The shape of the new economy

```
  habits ──► SOURCES table ──► payout ──► WALLET: coins, stars, XP (→ level), boss damage
                                (caps,                    │
                                boosts,                   ├─► recurring sinks: food, treats, boosts, freezes,
                                rested)                   │   rerolls, streak repair, mystery boxes
                                                          ├─► CATALOGUE: room items, rooms, wallpapers, wearables,
                                                          │   fur colours, device looks, expedition routes
                                                          │   (each behind an UNLOCK rule: level, bond, streak,
                                                          │   life stage, bosses, trophies, season)
                                                          └─► later: the real-life reward jar
  consistency ──► stars, trophies, streak milestones, boss tiers, bond ──► the gates above
```

### Two currencies

| | Coins | Stars |
| :--- | :--- | :--- |
| Earned from | Every habit, capped each day | Big wins only (table below) |
| A Steady player earns | about 150 a day | about 2 a day |
| Spent on | Food, treats, boosts, freezes, rerolls, most catalogue items | Legendary items, rooms, wearables, streak repair, season extras |
| Can it inflate? | Controlled by the caps and the sinks | No: every star is tied to an achievement that can only happen once, or once a day or week |

**Where stars come from**

| Win | Stars |
| :--- | ---: |
| Perfect Day | 1 |
| The hard quest of the day (see 4.3) | 1 |
| Weekly boss beaten | 2, +1 per tier above 1 |
| Weekly challenge done | 2 |
| Streak milestone: 7 / 14 / 30 / 60 / 100 / 200 / 365 days | 2 / 3 / 5 / 8 / 10 / 15 / 25 |
| Every 5th level | 1 |
| Weight milestone (each kg) | 2 |
| Plan week on target | 1 |
| Trophy: bronze / silver / gold / platinum | 1 / 2 / 5 / 15 |
| Season track tiers | some tiers |

A Steady player earns roughly 14 stars a week, plus trophies: about 450 over 6 months.

---

## 3. Fixing income (the faucets)

### 3.1 Remove the multipliers (this is most of the inflation)

| Now | New | Effect |
| :--- | :--- | :--- |
| Perfect Day doubles the day's coins | +40 XP, +25 coins, +1 star, 40 damage | Takes away about 38 % of a good player's income |
| Level-up pays 20 × level coins | No coins. Every level unlocks something (section 6); every 5th level gives a star | Income no longer grows with level |
| A gift holds 60 coins once every item is owned | Gifts hold items or consumables; once those run out, a treat | Free items stop turning into coins |
| A repeat souvenir pays 10 coins | It brings a souvenir from the theme's next route (6.6) | Same |
| A task in a focus round pays the task reward **and** the bonus | The bonus is the focus round's: +5 XP, +2 coins on top, not +10 / +4 | Stacking is smaller |
| Activity: per minute, plus checkpoints, plus the treasure | Per-minute coins removed: coins only from checkpoints, the treasure and extra miles. Per-minute XP stays, capped | One reward per stretch of exercise |

Estimated from the measured week, these changes alone bring the Steady player from about 500 coins a day to
about 140–150. The simulator will confirm it in phase 2.

### 3.2 Caps on every source

Every source gets a daily cap (in the sources table). Past the cap, the action still counts for goals, quests,
streaks and trophies. It only stops paying.

| Source | Cap a day |
| :--- | :--- |
| Water | goal + 4 bonus glasses (as now) |
| Tasks | 8 rewarded tasks (`kTaskRewardsPerDay`) |
| Activity XP | 90 (as now) |
| Focus rounds | 8 rewarded rounds |
| Expedition extra miles | 4 |
| All coins from habits | **Soft cap 200**: past it, coins pay half (quests, Perfect Day, the boss and trophies are not affected) |

### 3.3 New reward sources (each with a cap)

These come from Idea.md and the review. Each one rewards how well a habit is done, not only that it was done.

- **On time:** a dose within 30 minutes of its time, a task done by its due time, a weigh-in within the hour of
  its reminder: +50 % of that source's XP. Rewards the habit, not just logging it.
- **Clear the list:** every task of the day done, with at least 2 on the list: +20 XP, +10 coins, once a day.
- **Hydration combo:** each hourly reminder answered within 15 minutes adds 1 to the combo; at 4 in a row,
  +10 coins. An ignored hour resets it. No penalty. **Done** (Decisions_to_review.md, D60): it pays 10 XP and 10
  boss damage instead of coins, once a day, as 10 coins put two players over their targets.
- **Daily streak chest** (in the evening wrap-up): its size grows with the overall streak. Day 1 gives 5 coins,
  day 7 gives 40 coins and a treat; it resets with the streak, so it pays for consistency, not volume.
- **Welcome back (rested bonus):** each day away (no check-in) adds 1 rested day, up to 5. While you have rested
  days, XP pays +50 % until one day's worth is used up. This is the "no shame" comeback, together with a welcome
  back quest.

### 3.4 Exact undo, so nothing can be farmed

- **Level comes from total XP.** Save lifetime `xp_total` and work the level out from it, so an undo can take a
  level back, and redoing gives it again: nothing to farm. What you bought stays yours.
- **Coins can go below zero after an undo** ("-12 coins", in red). The shop is closed until it is paid back from
  new earnings. No more clamping at 0.
- **Quests and Perfect Day are checked again after an undo.** If one no longer holds, its reward is taken back.
- **Presents come in the morning.** The gifts earned by yesterday's quests and Perfect Day appear at the first wake
  of the next day ("The cat found something overnight"). An undo is no longer possible by then, and it is one more
  reason to look at the device each morning.
- **The tasks goal needs at least 1 task.** An empty list no longer counts as met.

---

## 4. Challenge

### 4.1 Adaptive weekly boss

- On Monday, the boss's HP = `0.8 × the median weekly damage of your last 3 weeks` (a floor of 300 for new players),
  times its tier. Damage only comes from habits, and the median ignores a single unusual week, so beating it takes
  about 5 good days at your own pace, for a Casual player as much as a Max one.
- **Tiers:** each boss beaten raises the tier (HP × 1.1 per tier, better loot, +1 star per tier); a boss not beaten
  by Sunday lowers it by one. The tier is shown with the boss ("Sofa Dragon - tier 4").
- **It heals on a missed day:** a day with fewer than 3 goals heals it 10 % of its HP (once a day). Consistency
  matters, not only bursts.
- **New bosses:** eight instead of four, with their own looks, so the rotation takes two months to repeat.
- **Loot** comes from the catalogue's boss pool, which grows as the catalogue does.

### 4.2 Weekly challenge

One harder goal a week, shown on the morning card on Mondays, e.g. "150 active minutes", "28 glasses before
noon", "5 days with every dose on time", "6 focus rounds". +2 stars, +60 coins. One reroll a week for coins.

### 4.3 Harder quests

Each day's three quests become an easy, a medium and a hard one. The hard one pays a star, e.g. "Every dose within
15 minutes", "Hit the water goal by 17:00", "Two activities today", "Clear a list of 4 or more tasks".
**Quest reroll:** 20 coins, then 40 the same day, then 80.

### 4.4 Streak milestones

Stars at 7, 14, 30, 60, 100, 200 and 365 days (section 2), with the cat celebrating. Each goal's own streak counts
towards its trophies.

---

## 5. Things to spend on

### 5.1 Recurring sinks (they never run out)

| Sink | Cost | What it does |
| :--- | :--- | :--- |
| **Food** (light upkeep) | Kibble 8 coins | The cat eats kibble once a day from its **pantry**, by itself, at the first wake after 07:00. You stock the pantry; you don't have to feed by hand. A reminder comes when 2 meals are left |
| | Fish dinner 20 coins | Served by hand (a tap on the bowl on the Cat page), instead of the day's kibble or after it: +10 mood that day |
| | Feast 50 coins | Served by hand: +10 mood and +10 % boss damage that day. One special meal a day |
| **Treats** | 15–40 coins | Catnip (a play animation and +5 bond), sardine (+10 mood), ball of yarn (+1 bond level's worth of pets today) |
| **Boosts** | 60–120 coins | Focus tea (+25 % focus-session XP today), boss bait (+20 % boss damage today), lucky charm (+15 % gift chance today). One boost a day |
| **Streak freeze** | 150 coins, then 300, then 600 | Can also be bought now, not only earned. Still at most 2 held. The price drops back at each new month |
| **Streak repair** | 5 stars + 1 per 10 streak days | Within 24 h of losing a streak, buy it back. Once a month |
| **Quest reroll** | 20 / 40 / 80 coins | Swap one of today's quests |
| **Mystery box** | 150 coins or 10 stars | A random catalogue item you don't own, from the box's pool. Not sold once the pool is empty |
| **Gift wrapping** (with social, later) | | Send a treat to a friend's cat |

**If the pantry is empty** when it's mealtime: the cat is "hungry" (a face like the other ignored-reminder faces),
and its mood stat is cut by 15 until it eats. Never health, never streaks, never during away mode. A new cat comes
with 7 kibble, and the first week (kitten) needs no food at all.

A Steady player's food costs about 60–100 coins a week: enough to matter, small next to 1,000 coins of income.

### 5.2 Away mode

Up to 14 days a year, set from Settings: food, the boss's healing, quests and streaks all pause. It is for
holidays and sick days. It is separate from streak freezes and doesn't use them up.

### 5.3 The catalogue (one-off purchases)

Everything you can own is one **catalogue**: about 100 entries at the start, more each season. Every entry has a
price (coins, stars or both) and an unlock rule.

| Category | Examples | Price range | Usually gated by |
| :--- | :--- | :--- | :--- |
| **Room items** (4 spots now, more in other rooms) | today's 12, plus lamp, bookshelf, cat tree, aquarium, window seat, record player | 60–1,200 coins | level |
| **Item upgrades** | Potted plant → leafy plant → flowering plant; scratching post → cat tree → cat tower | each tier ~2× the last | level, then stars |
| **Rooms** | Living room (start), Garden (more spots, outdoor items), Bedroom, Attic observatory, Castle | 40–150 stars | level + life stage |
| **Wallpapers and floors** | Stripes, stars, wood, tiles, a night sky, per room | 150–600 coins | level |
| **Wearables** | Collars, bandanas, hats, glasses, a cape | 200 coins – 40 stars | **bond level** ("the cat only wears it once it trusts you") |
| **Fur colours** | Ginger, grey, black, calico, a golden coat | 20–80 stars | life stage, trophies |
| **Device looks** | Clock faces for the always-on screen, colour themes, alarm tunes, celebration styles | 100–500 coins | level, streaks |
| **Expedition routes** | Walk: Beach route, City route; Weights: Volcano forge... each with new checkpoint names and 6 new souvenirs | 300 coins + 5 stars | treasures found on that theme |
| **Legendary** | Golden fish, Royal rug, Rainbow lamp, and new ones | not sold: boss loot, mystery boxes, trophies, the season track | |
| **Founder items** | for people who played before the overhaul | not sold | |

**Rotating stock:** each Monday, 3 catalogue items you haven't unlocked yet are "featured". They can be bought this
week without their gate (the price still applies), so something is always within reach. **Done**
(Decisions_to_review.md, D61): from the 9 locked entries nearest by level.

### 5.4 Later: the real-life reward jar

You set a reward and its price ("New trainers - 2,000 coins") from the web config page. Coins put in the jar are
spent; claiming it plays a celebration and records it. Later, because it needs the web page and should come once
the coin numbers are known.

---

## 6. Gates and unlocks

### 6.1 One unlock rule for everything

Every catalogue entry, room, feature and season reward uses the same rule: a list of requirements, all needed.

| Requirement | Example |
| :--- | :--- |
| Level | Lv 12 |
| Bond level | Bond 4 |
| Life stage | Adult |
| Best overall streak | 30 days |
| Bosses beaten / highest boss tier | 5 beaten / tier 3 |
| Trophies won (a count or a particular one) | 20 trophies / "Hoarder" |
| Treasures on a theme | 10 Iron dungeon treasures |
| Season | Winter 2026 only |

The shop shows what is missing ("Needs bond 4"), and Progress shows the next few unlocks, so there is always
something in sight.

### 6.2 Levels: something at every level

The XP curve stays `100 × level`, with XP only from habits (no level-up coins). A Steady player then reaches level
~20 in month 2 and ~38 at 6 months. Every level unlocks one or more catalogue entries or features, with bigger
things on every 5th level:

| Level | Unlocks (examples) |
| :--- | :--- |
| 2–9 | The first room items, kibble and fish dinner, the first wallpaper |
| 5 | Treats, quest reroll |
| 10 | Boosts, mystery boxes, the first expedition route |
| 15 | The Garden (with stars) |
| 20 | Item upgrades, device colour themes |
| 25 | The Bedroom; the third tier of upgrades |
| 30 | The Attic observatory |
| 40 | Castle; legendary upgrades |
| 50 | The last level. Past it, each "level" pays a star |

### 6.3 Bond does something

Bond levels unlock wearables, and the cat's own behaviour: at bond 3 it greets you when you wake the screen, at 5
it brings a small present once a week, at 7 it follows your finger, and at 10 it has a special idle animation. **Done** (D45, D62).

### 6.4 Life stage does something

Young cat (day 7): wearables can be bought. Adult (day 30): the Bedroom and fur colours. Elder (day 180, about the
6-month mark): an "elder" outfit, the Castle, and the cat's portrait for the room: the capstone of the 6-month arc.
**Done** (D63).

### 6.5 Personality traits (from Idea.md)

Each trait is worked out from the last 30 days (most activity: "athletic", most cleared task lists: "tidy", most
focus rounds: "studious", most water on time: "splashy"). The cat's top trait unlocks its own idle animation, and a
catalogue item for that trait.

### 6.6 Souvenirs keep going

Each expedition theme gets routes (5.3). A route has its own 6 souvenirs, so the treasure always brings something
new. A full route set is a trophy.

### 6.7 Trophies pay stars

The 80-trophy cabinet already designed in Idea.md becomes the main source of stars past the first months. Its tier
rewards become stars (bronze 1, silver 2, gold 5, platinum 15), and some gold trophies unlock catalogue items.

### 6.8 Seasons (after the 6-month arc, and alongside it)

- A season lasts 8 weeks (Winter, Spring, Summer, Autumn...). A **season track** of 30 tiers fills from the XP you
  earn anyway, and each tier gives something: a treat, coins, stars, and a few seasonal items not sold anywhere
  else. No paid track; it's a single-player game.
- Seasonal stock in the shop for the season's 8 weeks, and a seasonal boss for its last week.
- Season items come back two seasons later in mystery boxes, so missing one isn't permanent.

---

## 7. What the numbers aim for

These are the targets the simulator (section 9.6) checks. "Steady" is the main player the game is tuned for.

| Target | Max | Steady | Light | Casual |
| :--- | :--- | :--- | :--- | :--- |
| Coins a day | 180–220 | 130–170 | 100–130 | 50–80 |
| Stars a week (no trophies) | 16 | 14 | 10 | 4 |
| Spent on recurring sinks | 30–40 % | 30–40 % | 30–40 % | 30–40 % |
| Boss beaten on | Thu–Sat | Thu–Sat | Thu–Sat | Fri–Sun, or not |
| Level at 6 months | ~42 | ~38 | ~32 | ~22 |
| Catalogue bought at 6 months | ~95 % | ~80 % | ~60 % | ~30 % |
| Something new unlocked or affordable | every 1–2 days in month 1, every 3–5 days after | | | |

---

## 8. Start again: the new game

- The save version goes to 2, and the save moves to the card (`/sdcard/PET/SAVE.TXT`, with the NVS mirror). A version 1 save on the device **starts a new game** (a new cat, no history); the old
  save stays in the backup file, as it does today for an unknown version.
- **The device settings are kept:** sound and volumes, brightness, screen turning, the alarm, the vitamins and their
  times, the water and activity goals, the reminder times, the expedition length and the focus-session settings.
  Weights, the plan, tasks, streaks, day logs and all of the economy start fresh.
- The new game also records that you are a founder: the cat starts with a **Founder's scarf** and a **Founder plaque**
  for the room (two catalogue entries that are never sold).
- This needs a change to the coding rules: today a version 1 save must keep loading. Section 5 gets one line: "a
  version 1 save is read only for its device settings and the founder items; everything else starts fresh". The
  `tests/saves/` files stay as they are, and `old_saves_still_load` checks that they turn into a new founder game
  with their settings kept.
- Because it is a fresh start, the new save format can be clean from the start (catalogue items saved by key, not
  by position, see 9.4).

---

## 9. The code: one economy module

### 9.1 What changes for a feature

Today each feature picks a `balance::kReward...` constant and calls `give_reward`, and expeditions keep their own
loot totals. After the change, a feature only says what happened:

```cpp
void Game::drink(Time now) {
  tick(now);
  int d = day_of(now);
  DayLog& today = edit_day(d);
  today.glass_minutes.push_back(day_minute(now));
  earn(Source::Glass, d);               // the table decides the payout, the caps and the boosts
  emit(EventType::Drank, today.glasses());
  check_goals(now);
}

bool Game::undo_drink(Time now) {
  ...
  unearn(Source::Glass, d);             // takes back exactly what that glass paid
}
```

### 9.2 The sources table (`balance.hpp`)

Every way to earn is one line. The bonus glass, the task cap and the per-minute activity XP are all just columns.

```cpp
enum class Source { Glass, BonusGlass, Vitamin, VitaminOnTime, Task, TaskOnTime, ClearList, WeighIn,
                    ActivityMinute, Checkpoint, Treasure, ExtraMile, PersonalBest, FocusRound, FocusTask,
                    FocusSkip, Quest, HardQuest, PerfectDay, WeeklyChallenge, StreakChest, Milestone,
                    PlanWeek, Boss, Trophy, ... };

struct SourceRule {
  Source source;
  int xp, coins, stars, damage;
  int daily_cap;    // times a day it pays (0 = no cap)
  bool soft_capped; // counts towards the daily coin soft cap
};
constexpr SourceRule kSources[] = {
    {Source::Glass,      5, 1, 0, 5, 0, true},   // the goal itself limits it
    {Source::BonusGlass, 8, 2, 0, 8, 4, true},
    {Source::Task,      15, 3, 0, 15, 8, true},
    {Source::PerfectDay, 40, 25, 1, 40, 1, false},
    ...
};
```

### 9.3 The economy (`features/economy.cpp`)

- `Payout earn(Source source, int day, int count = 1)`: looks up the rule, applies the cap (by counting how many
  times the source paid that day), the soft cap, the day's boost and the rested bonus, then adds to the wallet,
  damages the boss, records it in the day's counters, and emits one `EventType::Earned` event with the source and
  the payout.
- `void unearn(Source source, int day, int count = 1)`: the exact reverse. Because caps count how many times a
  source paid, the reverse of the 10th task (past the cap of 8) pays back nothing, and the reverse of the 8th takes
  back the full amount.
- **Day counters instead of running totals:** `DayLog` keeps how many times each source paid that day and what it
  paid in total, as two fixed arrays (`uint16_t` per source, about 128 bytes a day; no allocations). That is all an undo needs, and it answers "where did today's coins come from" for the wrap-up and
  for tuning.
- **The wallet:** `struct Wallet { int coins, stars; int xp_total; }`. Level is `level_for_xp(xp_total)`.
  `spend(Price)` fails if there isn't enough; only `unearn` can take a balance below zero.
- **Boosts and the rested bonus** live in one function, `multiplier(source, day)`, so they can never pile up in ways
  nobody planned.
- **Expeditions keep counts, not loot:** `TripReport` keeps checkpoints, rounds and tasks; the loot shown is
  worked out from the table, and a discard or a skip calls `unearn` for each.

### 9.4 The catalogue (`features/catalog.cpp`)

```cpp
enum class Kind { RoomItem, Upgrade, Room, Wallpaper, Wearable, Fur, DeviceLook, Route, Consumable, Founder };

struct CatalogEntry {
  const char* key;    // saved by key: "rug_round", "hat_beanie", "food_kibble"
  const char* name;
  Kind kind;
  int slot;           // where it goes: a room spot, the cat's head, the clock face...
  Rarity rarity;
  int stack;          // 1 = owned once; more for consumables (the pantry holds up to 14 kibble)
  const char* upgrades_from; // the item this upgrades (nullptr = none)
};
```

Prices and unlock rules go in `balance.hpp` in a table at the same index (as `kItemPrices` is today), with a
`static_assert` that the two tables are the same length.

- **Inventory** is saved by key (`own rug_round 1`, `own food_kibble 6`), so the catalogue can be reordered,
  and entries removed, without breaking a save. In RAM it is one byte per catalogue entry (the count), found by
  the entry's position, so owning things needs no allocations.
- **Art is named, not linked in.** An entry's `key` is also its sprite's name in the asset pack on the card
  (`item_rug_round`, its thumbnail `thumb_rug_round`). Adding an item never makes the firmware bigger.
- One `buy(key)`, `undo_buy(key)`, `use(key)` (eat, treat, boost), `equip(key)`, and `owned(key)`. The room, the
  pantry, the wardrobe and the device looks all use them.
- Gifts, boss loot, mystery boxes, trophies and season tiers all give items through the same `grant(key)`.

### 9.5 Unlock rules (`features/unlocks.cpp`)

```cpp
struct Requirement {
  int level = 0, bond_level = 0, best_streak = 0, bosses = 0, boss_tier = 0, trophies = 0;
  LifeStage stage = LifeStage::Kitten;
  int season = -1; // -1 = any
};
UnlockCheck Game::check(const Requirement& need) const; // met, or the first thing missing ("Bond 4")
```

Used by the catalogue, the rooms, features (treats at level 5), the season track and the level-up announcements.
"What does level 12 unlock?" becomes a search of the tables, not a hard-coded list.

### 9.6 The economy simulator (`tools/economy_sim`)

A small program built with the tests: the four players from Current_system.md play 180 days of the real game code,
and it prints coins, stars, levels, the boss days and the share of the catalogue owned. A test runs it for 90 days
and fails if a target in section 7 is broken. Every change to `balance.hpp` is checked against it.

### 9.7 Events and the UI

- `EventType::Earned` (source, payout) replaces the coin amounts carried by today's `FocusDone`, `Checkpoint`,
  `PomodoroRoundBonus`... `notifications.cpp` keeps one table line per source for its message.
- `EventType::Spent`, `Unlocked`, `StarEarned`, `Hungry`. Events carry numbers, not text; the UI writes the words.
- Everything one action earns becomes **one** pop-up ("+35 XP +13 coins +1 star"), not one per source. **Done** (D65).
- The UI shows the wallet in one widget (`wallet_label`: a coin and a star icon with "1,240" and "38") on Home's
  status line, Progress and the Shop.
- The Shop page gets categories (Room, Cat, Pantry, Device, Stars). Each is a scrolling list with the gate or price
  on the right, built from about 8 reused rows, with its thumbnails loaded from the card when the category opens.
  The pantry is also on the Cat page.
- ~~Home draws the room as one picture~~: not built, measured as too little gain for its memory (D67). Fur colours
  swap the cat's palette; wearables are small overlays (Storage_and_speed_plan.md, section 7).

### 9.8 Files

| File | Holds |
| :--- | :--- |
| `src/game/economy.hpp` | `Source`, `Payout`, `Wallet`, `Price`, `Requirement`, `CatalogEntry`, `Kind` |
| `features/economy.cpp` | `earn`, `unearn`, `spend`, caps, the soft cap, boosts, rested bonus, levels from XP |
| `features/catalog.cpp` | The catalogue table, buy/use/equip/grant, the pantry, mystery boxes, rotating stock |
| `features/unlocks.cpp` | Requirements, "what's next", level-up announcements |
| `features/boss.cpp` | The adaptive boss, tiers, healing, loot (moved out of `rewards.cpp`) |
| `features/seasons.cpp` | Seasons and their track |
| `features/trophies.cpp` | The trophy cabinet (designed in Idea.md) |
| `rewards.cpp`, `room.cpp` | Removed: their parts move to the files above |

### 9.9 How to add things afterwards

| To add | You change |
| :--- | :--- |
| A reward for a new habit | One line in `kSources`, one `earn(Source::X, d)` in the feature (and `unearn` in its undo), one line in `notifications.cpp` |
| A room item, hat or wallpaper | One line in the catalogue, one in its prices table, and a sprite |
| A new consumable | A catalogue line, and what `use()` does for it |
| A new gate | A field in `Requirement` and one line in `check()` |
| A new currency (gems, tickets) | A field in `Wallet` and `Price`, and a column in `kSources` |
| A new season | One line in the seasons table, its items in the catalogue |

---

## 10. Order of work

Each phase ends with the build, the tests and the simulator passing, `perf` and `mem` on the board within the
budgets of Storage_and_speed_plan.md, and can be used on the device. Phase 0 changes no art or saved data, so it
can come before the groundwork.

| Phase | What | Needs art |
| :--- | :--- | :--- |
| **G. Groundwork** | Everything in [Storage_and_speed_plan.md](../Storage_and_speed_plan.md): the SD card, the asset pack and its cache, the save on the card, the partition table for OTA, the budgets. Before any phase below that adds art or saved data | No |
| **0. Stop the leaks** | **Done.** Fix the undo exploits, the task cap, and the empty-list goal in today's code. Small, and worth doing even before the rest | No |
| **1. The economy core** | **Done.** `economy.hpp`, the sources table, `earn`/`unearn`, the day counters, the wallet with levels from XP, the `Earned` event. Today's numbers, so nothing changes for the player yet. The simulator and its test | No |
| **2. New save, new numbers** | **Done, not on the board yet** (it starts a new game). Save version 2 (a fresh start, founder items), stars, the faucet changes from 3.1 and 3.2, presents in the morning | A star icon |
| **3. Catalogue and gates** | **Done, not on the board yet** (it needs phase 2). The catalogue, unlock rules, the shop with categories, levels that unlock something each time, about 40 entries to start (38: Decisions_to_review.md D25–D29) | Room items, wallpapers |
| **4. Recurring sinks** | **Done, not on the board yet** (D30-D34 in Decisions_to_review.md). The pantry and food, treats, boosts, freezes and rerolls for sale, streak repair, mystery boxes, away mode | Food bowl, treat icons, the hungry face |
| **5. Challenge** | **Done, not on the board yet** (D35-D41 in Decisions_to_review.md). The adaptive boss with tiers and healing, eight bosses, the weekly challenge, easy/medium/hard quests, streak milestones, on-time bonuses, clear the list, the streak chest | Four new bosses |
| **6. Long game** | **Done, not on the board yet** (D42-D49 in Decisions_to_review.md): trophies, wearables, fur colours, bond perks, scenes, upgrades, expedition routes, personality traits. Bond 7 and 10 perks and the Elder portrait done later (D62, D63). Trophies paying stars, bond and life-stage perks, wearables, fur colours, rooms, upgrades, expedition routes, personality traits | Wearables, rooms |
| **7. Seasons** | **Done** (D50 to D53). The season track, seasonal stock and bosses, the rested bonus and welcome-back quest | Seasonal items |
| **8. Later** | **Not started, on hold** (D64). The real-life reward jar (with the web config page), social gifts | |

---

## 11. Wearables on the cat

Each wearable is one small sprite, drawn over the cat at an anchor point (head, neck or face). Each cat pose and
life stage lists its anchor points in a small table beside its sprite, so a new wearable needs one sprite and no
change to the cat art. Fur colours are a palette swap of the cat sprites (LVGL recolouring), so they need no new
art either.

## 12. Still open

Settled since (Decisions_to_review.md):

- The exact catalogue: 108 entries, their prices and gates in `balance::kCatalogRules`, checked by the economy
  simulator (D25 onwards).
- The eight bosses' names (A3, which lists their pictures, still to draw) and the seasons' items (D51 onwards).
- The weekly challenge and the hard quest have pools of their own (D36, D37).
