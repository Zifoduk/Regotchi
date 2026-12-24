# The reward economy as it is today

This describes how XP, levels, coins, the weekly boss and the items you can collect work now (December 2026),
how they connect in the code, and what goes wrong. It is the starting point for the overhaul in
[Overhaul_plan.md](Overhaul_plan.md).

Every number comes from [balance.hpp](../../src/game/balance.hpp). The figures in "Measured" came from driving the
real game code (`pet_core`) through 91 simulated days for four kinds of player.

---

## 1. The pieces

| Piece | What it is | Saved as | Spent on |
| :--- | :--- | :--- | :--- |
| **XP** | Fills the level bar | `state.xp` (XP into the current level) | Nothing; it only levels you up |
| **Level** | 1, 2, 3... | `state.level` | Unlocks shop items (up to level 10) and pays coins |
| **Coins** | The currency | `state.coins`, and `DayLog::coins` (earned that day) | The shop only |
| **Boss damage** | Hurts this week's boss | `state.boss.hp` | Beating the boss |
| **Bond** | Grows with petting and checking in | `state.bond` | Nothing; shown as "bond level" on Progress |
| **Streaks** | Days in a row (overall, plus one per goal) | `state.streaks` | Streak freezes are earned from them |
| **Room items** | 12 things for the cat's room | `state.room.owned` (bits) | Placed in one of 4 spots |
| **Souvenirs** | 6 per expedition theme, 24 in all | `state.souvenirs[type]` (bits) | Nothing; a collection |
| **Mystery gifts** | Wrapped presents waiting on Home | `state.room.gifts_waiting` | Opened, they hold a room item or coins |

Every reward is one `balance::Reward {xp, coins, damage}`, and every reward goes through one function,
`Game::give_reward()` in [rewards.cpp](../../src/game/features/rewards.cpp). That function adds the XP and coins,
damages the boss and levels you up.

---

## 2. Where rewards come from

### Habits (each can be undone, and undoing takes the reward back)

| Source | XP | Coins | Damage | Limit | Code |
| :--- | ---: | ---: | ---: | :--- | :--- |
| Glass of water, up to the goal | 5 | 1 | 5 | the goal (8) | `water.cpp` |
| Bonus glass past the goal | 8 | 2 | 8 | 4 a day | `water.cpp` |
| Vitamin dose | 10 | 2 | 10 | one per vitamin per day | `vitamins.cpp` |
| Task done | 15 | 3 | 15 | **none** | `tasks.cpp` |
| Weigh-in | 10 | 2 | 15 | 1 a day | `weight.cpp` |
| Activity, per minute | 1 | 1 per 5 min | 1 | 90 XP a day; coins and damage uncapped | `activity.cpp` |

### Expeditions (while exercising, [focus.cpp](../../src/game/features/focus.cpp))

| Source | XP | Coins | Damage | When |
| :--- | ---: | ---: | ---: | :--- |
| Checkpoint | 8 | 3 | 5 | every 10 min (15 for a walk) before the treasure |
| Treasure | 30 | 15 | 25 | at the trip length (25 min by default) |
| Extra mile | 10 | 4 | 5 | every 15 min after the treasure |
| Personal best | 20 | 8 | 0 | first time a session beats the longest of its type (once that is 10+ min) |
| Souvenir repeat | 0 | 10 | 0 | a treasure once all 6 of the theme's souvenirs are found |

These come **on top of** the per-minute activity reward, and the expedition XP is not capped.

### Focus sessions ([pomodoro.cpp](../../src/game/features/pomodoro.cpp)); only with focus rounds of 15 min or more

| Source | XP | Coins | Damage |
| :--- | ---: | ---: | ---: |
| Focus round run to the end | 20 | 8 | 10 |
| Session task ticked off in a round | 10 | 4 | 5 (**on top of** the task's own 15/3/15) |
| Skipping a focus round | loses every bonus so far, plus 15 XP and 6 coins | | |

### Goals and milestones (never taken back by an undo)

| Source | XP | Coins | Damage | Code |
| :--- | ---: | ---: | ---: | :--- |
| Quest done (3 a day) | 25 | 10 | 0 | `goals.cpp` |
| Perfect Day (all 4 goals) | 50 | **the day's coins again** | 40 | `goals.cpp` |
| Weight milestone (each kg of 7-day average) | 50 | 25 | 0 | `weight.cpp` |
| Plan week on target | 40 | 20 | 30 | `weight_plan.cpp` |
| Weekly boss beaten | 100 | 50 | 0 | `rewards.cpp` |
| Level-up | 0 | **20 × the new level** | 0 | `rewards.cpp` |
| Gift, once every item is owned | 0 | 60 | 0 | `room.cpp` |

---

## 3. Levels

- Level n → n+1 costs `100 × n` XP (`kXpPerLevelStep`). XP resets to the remainder at each level.
- Total XP to reach a level: `50 × L × (L − 1)`.

| Level | 5 | 10 | 15 | 20 | 30 | 50 |
| :--- | ---: | ---: | ---: | ---: | ---: | ---: |
| Total XP | 1,000 | 4,500 | 10,500 | 19,000 | 43,500 | 122,500 |
| Level-up coins (that level) | 100 | 200 | 300 | 400 | 600 | 1,000 |

- A level-up pays `20 × new level` coins (`kCoinsPerLevel`) and announces any shop item that level unlocks.
- Unlocks: rug 1, plant 2, picture 3, clock 4, scratching post 5, star rug 6, moon poster 7, fish bowl 8,
  bunting 10. **Nothing unlocks after level 10.**
- Levels never go down. `give_reward` with negative XP stops at 0 XP within the level.

---

## 4. Coins and the shop

**Earning:** all the sources above. `DayLog::coins` records what was earned each day, level-up bonuses and gift
coins included. Perfect Day reads that number to double it.

**Spending:** there is one way to spend coins, `buy_item()` in [room.cpp](../../src/game/features/catalog.cpp).

| Item | Rarity | Spot | Price | Level |
| :--- | :--- | :--- | ---: | ---: |
| Round rug | Common | Rug | 80 | 1 |
| Potted plant | Common | Floor | 100 | 2 |
| Fish picture | Common | Wall left | 120 | 3 |
| Wall clock | Common | Wall right | 150 | 4 |
| Scratching post | Rare | Floor | 300 | 5 |
| Star rug | Rare | Rug | 350 | 6 |
| Moon poster | Rare | Wall left | 400 | 7 |
| Fish bowl | Rare | Floor | 450 | 8 |
| Bunting | Rare | Wall right | 500 | 10 |
| Golden fish, Royal rug, Rainbow lamp | Legendary | | not sold | |

Buying everything costs **2,450 coins**, once. Each item is bought once and never used up.

**Free items:**

- **Mystery gifts:** each quest done has a 30 % chance of a gift, and a Perfect Day always brings one, with at most
  1 a day. A gift holds an item you don't own (legendary 5 %, rare 25 %, otherwise common), or 60 coins once
  you own everything. Gifts ignore the level unlocks.
- **Boss loot:** a beaten boss drops a rare or legendary item you don't own.

---

## 5. The weekly boss

- 500 HP, a new one every Monday, rotating through Couch Goblin, Snack Slime, Sofa Dragon and Snooze Ghost.
- Every reward's `damage` hurts it. An undo heals it, unless it is already beaten.
- Beaten: +100 XP, +50 coins and a loot item. Once it is down, damage does nothing for the rest of the week.

---

## 6. Goals, quests, streaks

- **Four daily goals:** water (goal glasses), vitamins (every dose), activity (goal minutes), tasks (every task
  on today's list done; an **empty list counts as done**).
- **Quests:** 3 a day from 8 kinds, picked from the day number (not saved). 25 XP and 10 coins each, plus a
  chance of a gift.
- **Perfect Day:** all 4 goals met. +50 XP, the day's coins again, 40 damage and a gift.
- **Streaks:** worked out when the day closes at 04:00. The overall streak needs 3 of the 4 goals. Every 7th
  day of the streak earns a freeze (2 at most), and a freeze is used up to save a missed day. Each goal has its own
  streak too. Streaks pay nothing on their own.

## 7. The other progress

- **Bond:** +1 per pet (the first 10 a day) and +2 for the day's first check-in. Bond level = bond / 50 + 1.
  **It does nothing.**
- **Life stage:** from the cat's age: kitten (under 7 days), young (under 30), adult (under 180), elder.
  **It does nothing for rewards.**
- **Souvenirs:** each treasure brings home the theme's next souvenir. Once all 6 are found, each treasure pays
  10 coins instead.
- **Personal bests:** the longest session of each activity type.

---

## 8. Undo: what is taken back and what isn't

The coding rule (4.2) says every reward can be undone exactly. In practice:

| Taken back | Kept after the undo |
| :--- | :--- |
| The action's own XP, coins and damage | Levels gained, and their coin bonus |
| A focus session's task bonus | Quests done, and their gift chance |
| An expedition's loot (on discard) | Perfect Day, its doubled coins, and its gift |
| | A beaten boss and its loot |

`give_reward` clamps XP and coins at 0, so an undo after you have spent the coins takes back nothing.

---

## 9. How the code fits together

```
 habit action (drink, complete_task, activity_finish, tick_focus, pomodoro_finish_focus, log_weight ...)
   │  give_reward(d, balance::kRewardX)          ◄── each feature picks its own constant and calls this
   ▼
 rewards.cpp  give_reward ──► state.xp / state.coins / DayLog::coins
   │                     ├──► damage_boss ──► BossDefeated ──► drop_boss_loot (room.cpp) + give_reward(kRewardBoss)
   │                     └──► level-up loop ──► LevelUp event + coin bonus + announce_unlocks (room.cpp)
   ▼
 check_goals (goals.cpp)  ──► quests ──► give_reward(kRewardQuest) + find_gift (room.cpp)
                          └─► Perfect Day ──► give_reward(day's coins) + find_gift
 close_day (goals.cpp, at 04:00) ──► streaks, freezes, reward_plan_week (weight_plan.cpp)
```

- **Rewards are spread over 9 feature files.** Each one calls `give_reward` with its own `balance::kReward...`
  constant, and builds its own pop-up text ("+20 XP  +8 coins" is put together in `pomodoro.cpp`).
- **Expeditions count their own loot twice.** Focus and pomodoro each keep a `TripReport` with running XP, coin
  and damage totals beside the real ones, so that a discard or a skip knows how much to take back.
- **Events say "coins" in their value.** `FocusDone`, `Checkpoint`, `PomodoroRoundBonus` and others put the coin
  amount in `value`, so the UI's text is tied to coins.
- **The shop is the room.** `room.cpp` holds the item table, the prices (by position in `kItemPrices`), level
  unlocks, gifts and boss loot. There is no general idea of "something you can buy" or "something you own".
- **Nothing records where coins came from or went to**, apart from the day's total.
- **UI that reads rewards:** Home's status line (`Lv 6 - 1197 coins`), the Progress overlay (XP bar, next unlock,
  bond), the Shop page, the boss in Home's corner, the morning card, the evening wrap-up and the Sunday report card.

---

## 10. Measured

Four players, each doing the same thing every day for 91 days. They buy anything they can afford as soon as they
can, and open every gift.

| Player | Each day |
| :--- | :--- |
| Max | 12 glasses, vitamin, weigh-in, 6 tasks, a 4-round focus session, 45 min activity |
| Steady | 8 glasses, vitamin, 4 tasks done in a 4-round focus session, 30 min activity, weekly weigh-in |
| Light | 8 glasses, vitamin, 3 tasks, 30 min activity, weekly weigh-in |
| Casual | 5 days a week: 6 glasses, vitamin, 2 tasks, 20 min activity |

| | Max | Steady | Light | Casual |
| :--- | ---: | ---: | ---: | ---: |
| Coins earned a day | 593 | 498 | 330 | 89 |
| Every shop item owned by day | **4** | **5** | **6** | 12 |
| Coins actually spent in the shop | 1,250 | 1,250 | 500 | 380 |
| Coins left over on day 91 | 52,722 | 44,048 | 29,544 | 7,756 |
| Level 10 (the last unlock) reached on day | 9 | 11 | 15 | 33 |
| Level on day 91 | 31 | 28 | 23 | 16 |
| Boss beaten on | **Tuesday** | **Tuesday** | Wednesday | Friday |

Where a Steady player's coins came from in week 5:

| Source | Share |
| :--- | ---: |
| Perfect Day (doubling) | about 38 % |
| Level-up bonuses | about 20 % |
| Focus session bonuses and tasks | about 23 % |
| Gifts (all items owned, so 60 coins each) | about 13 % |
| Activity, expedition, water, vitamins, weigh-in, quests | the rest |

---

## 11. What goes wrong

### Broken rules (fix first, whatever the overhaul)

**All four are fixed (phase 0 of the overhaul plan)**: undo is exact (levels, coins below 0, quests and Perfect
Day), tasks pay for 8 a day, and an empty list no longer meets the tasks goal. The rest of this document describes
the game before that fix.

1. **Undo makes coins and levels from nothing.** Coins are clamped at 0, so earning, spending, then undoing
   leaves the coins spent and the reward still counted. Levels are never taken back either. Checked: finish 30 tasks
   (level 3, 190 coins), buy 180 coins of items, undo all 30 (still level 3, 0 coins), redo them: **level 4 and
   170 coins**. Repeat for as much as you like.
2. **Tasks have no limit.** Each task pays 15 XP and 3 coins, so adding and ticking off trivial tasks prints
   rewards.
3. **An empty task list meets the tasks goal**, so a Perfect Day only needs water, vitamins and activity.
4. **Quests and Perfect Day survive an undo**: drink two glasses before noon, collect the quest, undo both.

### Inflation

5. **Rewards multiply.** Perfect Day doubles everything earned that day, level-up bonuses and gift coins included.
   It is over a third of a good player's income.
6. **Income grows with level.** The level-up bonus is 20 × level, so the longer you play, the more you earn.
7. **Rewards stack.** A task done in a focus round pays twice, and an exercise minute pays per minute, at checkpoints
   and at the treasure.

### Nothing to spend on

8. **One sink, and it runs out.** The shop is 2,450 coins in total, bought once. After that, coins have no use.
9. **The shop is mostly given away.** Gifts (up to one a day) and boss loot hand out the items, so a good player
   pays for about half of them. The shop is empty by day 4 to 6.
10. **Once you own everything, rewards turn into more coins** (gifts and repeat souvenirs), just when there is
    nothing to buy.

### No challenge, no long game

11. **The boss is beaten by Tuesday.** A good day does over 300 damage against 500 HP, so the boss is beaten two
    days into the week and the rest of the week has no target.
12. **Levels stop meaning anything at level 10**, reached in under two weeks.
13. **Bond, life stage, streak length and souvenirs unlock nothing.**
14. **Everything rewards the same way.** A glass of water and a perfect week both just add XP and coins; there is
    nothing scarce to aim for.

### Hard to extend

15. Adding a reward source, something to buy or a new currency means touching `give_reward`, a feature file,
    `balance.hpp`, `events.hpp`, `notifications.cpp` and often `TripReport`, each in its own way. See the overhaul
    plan's architecture section.
