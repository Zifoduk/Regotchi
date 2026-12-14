# Decisions

Every choice made with default values while building the first version. Each one can be changed.

- **Game-balance numbers** live in [src/core/balance.hpp](../src/core/balance.hpp). Change the number there and update this file.
- **Other choices** say where they live.

Status key:

- **Default:** a reasonable starting value; tune it after playtesting.
- **Provisional:** a stand-in until something else exists (real art, the web page, the hardware).

---

## Technology

| Decision | Choice | Why | Status |
| :--- | :--- | :--- | :--- |
| Language | C++17 for logic and UI, C for generated assets | Runs on the ESP32-S3 (ESP-IDF and Arduino) and on the desktop | Default |
| Graphics library | LVGL v9.4.0 | Industry standard for ESP32 displays; same code in the simulator and on the device | Default |
| Simulator | SDL2 window, 466×466, masked to a circle | Lets everything be built before the board arrives | Default |
| Build system | CMake (desktop) | Simple; PlatformIO or ESP-IDF is added when the board arrives | Provisional |
| Colour depth | RGB565 (16-bit) | What the AMOLED panel uses, so the simulator shows the same colours | Default |
| Sprite storage | Uncompressed ARGB8888 compiled into the firmware (64 KB per 128×128 sprite, about 1.9 MB for the current 42 sprites) | Simplest and always renders correctly. Can switch to indexed colour (about 4× smaller) if flash gets tight | Provisional |
| Sprite scaling | 128×128 art drawn at exactly 2× (256×256 on screen), no smoothing | Integer scaling keeps the pixel art crisp | Default |
| Fonts | LVGL's built-in Montserrat (14, 16, 20, 28, 48) | Available immediately. A pixel font would suit the art better later | Provisional |
| Save format | Plain text, one record per line | Easy to read and edit while testing. On the device it goes into flash (NVS) | Default |
| Save timing | 2 s after any change | Few writes (flash wear) without losing much on power loss | Default |
| Architecture | Game rules (`src/core`) have no graphics or hardware code; the UI reads them; hardware sits behind `hal::Platform` | Rules are unit-tested; only `platform/` changes for the ESP32 | Default |

## Screen and UI

| Decision | Choice | Why | Status |
| :--- | :--- | :--- | :--- |
| Background | Pure black | AMOLED: black pixels are off, which saves power | Default |
| Sprite backdrop | A dark plum disc (`#2A2330`) behind every sprite | The art's black outlines disappear on a black background | Default |
| Navigation | Swipe left and right between 8 pages: Home, Water, Vitamins, Activity, Weight, Tasks, Progress, Alarm | One gesture covers everything; dots at the bottom show the current page | Default |
| Home ring | 4 arcs (water blue, vitamins green, activity orange, tasks purple), gap at the bottom for the page dots | One glance shows the whole day | Default |
| Notifications | A pink "toast" at the top, 2.6 s each, queued | Never covers the cat | Default |
| Dimming | After 20 s untouched: brightness 70/255 by day, 16/255 at night. Never fully off | AMOLED always-on display; burn-in risk is low because the cat bobs | Default |
| Auto-return | Back to the home screen after 60 s untouched | The cat is the point | Default |
| Petting | Stroke across the cat (about 140 px of finger movement) | A plain tap makes the cat hop, so pets need a stroke | Default |
| Undo water | Long-press the glass | Mistaken taps are common | Default |
| Units | kg, litres, 24-hour clock | Matches a UK/EU user. Could become a setting | Default |
| Sounds | Short square-wave chiptunes (tap, drink, reward, fanfare, reminder, alarm, purr) | Matches the 8-bit style | Default |

## Time

| Decision | Value | Why | Status |
| :--- | :--- | :--- | :--- |
| Day rollover | 04:00, not midnight | A glass of water at 01:00 still counts for "today" | Default |
| Night (cat sleeps) | 23:00–07:00 | Typical sleep window; the ringing alarm wakes the cat | Default |

## Stats (each 0–100)

| Stat | Driven by | Rule | Status |
| :--- | :--- | :--- | :--- |
| Hydration | Water | Expected intake ramps from 0 at 08:00 to the full goal at 21:00. Each glass behind schedule costs 25 points | Default |
| Energy | Activity | 20 + 80 × (today's minutes + half of yesterday's) / goal | Default |
| Health | Vitamins | 100 − 20 per missed dose over the last 7 days. A dose is missed 2 h after its time | Default |
| Mood | Tasks and petting | 40 + 60 × share of today's tasks done (70 if there are no tasks), +5 per pet, up to +20 | Default |
| Overdue weigh-in | Weight | All four stats × 0.85 while a weigh-in is overdue | Default |

**Mood → sprite** (first match wins):

1. Night → sleep
2. Health below 40 → sick
3. Average below 40, or any stat below 15 → sad
4. Average 75 or more → happy
5. Otherwise → idle

Short reactions (drinking, pills, activity, rewards) override this for 2–3 s.

## Trackers

| Decision | Value | Status |
| :--- | :--- | :--- |
| Water goal | 8 glasses × 250 ml = 2 L | Default |
| Activity goal | 30 minutes a day | Default |
| Activity presets | Walk 30, Gym 45, Yoga 20, Run 30 (minutes) | Default |
| Vitamins | One: "Multivitamin" at 09:00. Up to 3 fit on screen | Provisional: set from the web page later |
| Tasks | Up to 5 shown per day. Tasks without a date show until done; overdue tasks carry over | Default |
| Adding tasks | Only from the (not yet built) web page; the simulator's **N** key adds samples | Provisional |
| Alarm | One alarm, default 07:00 on weekdays, **off** until switched on. Stroke the cat to stop it; snooze is 9 min; it stops by itself after 10 min | Default |

## Weight (always on, cannot be disabled)

| Decision | Value | Why | Status |
| :--- | :--- | :--- | :--- |
| Average | 7-day rolling mean of daily entries | Smooths daily water-weight swings | Default |
| Starting point | The first weigh-in | No setup needed | Default |
| Goal | 90 % of the first weigh-in | A common first target. Editable from the web page later | Provisional |
| Body stages | 5 (0 = starting shape … 4 = goal reached), evenly spaced between start and goal | — | Default |
| Stage changes | At most one step per day, in either direction | Changes feel gradual | Default |
| Weigh-in cadence | Required at least every 7 days; reminder at 08:00 when due | The spec says weekly | Default |
| First weigh-in | Required from day one: the cat holds up a scale until you log one | The feature is mandatory | Default |
| Milestones | Every 1 kg of 7-day average lost: +50 XP, +25 coins | — | Default |
| Best shape | The lowest 7-day average, shown on the Weight page | — | Default |
| One entry per day | Logging again the same day replaces the value without a second reward | Stops reward farming | Default |

## Gamification

| Decision | Value | Status |
| :--- | :--- | :--- |
| Rewards (XP / coins / boss damage) | Glass 5/1/5 · Vitamin 10/2/10 · Activity 20/5/20 · Task 15/3/15 · Weigh-in 10/2/15 · Quest 25/10/0 · Focus 30/15/25 | Default |
| Water reward cap | Only the first goal + 4 glasses earn rewards | Default |
| Levels | Level n → n+1 costs 100 × n XP; a level-up gives 20 × new level coins | Default |
| Daily quests | 3 a day from a pool of 8, picked by the date so they're stable all day | Default |
| Perfect Day | All 4 daily goals: +50 XP, the day's coins doubled, 40 boss damage | Default |
| Streak day | 3 of the 4 daily goals (water, vitamins, activity, tasks; no tasks counts as met) | Default |
| Per-habit streaks | Water, vitamins, activity and tasks each have their own | Default |
| Streak freezes | Earn 1 for every 7-day streak, hold at most 2. Used automatically on a missed day | Default |
| Weekly boss | 500 HP, resets on Monday. Rotates: Couch Goblin, Snack Slime, Sofa Dragon, Snooze Ghost. Defeat: +100 XP, +50 coins | Default |
| Bond | +1 per pet (first 10 a day), +2 for the first check-in each day; a new bond level every 50 | Default |
| Life stages | Kitten for < 7 days, Young cat < 30, Adult < 180, then Wise elder | Default; no separate art yet, label only |
| Focus expedition | 25 min (lay the device face down). Finishing gives coins and XP; picking it up early gives nothing | Default |
| Desk tap | Logs one glass of water | Default |
| Shake | Plays with the cat (counts as a pet) | Default |

## Not built yet

These are in [Idea.md](Idea.md) but not in this first version:

- **Shop and room decoration:** coins are earned but can't be spent yet.
- **Collectibles and mystery gifts.**
- **Mini-games, cat dreams, photo album, seasonal events.**
- **Companion web page:** adding tasks, setting the vitamins, weight goal and water goal, charts.
- **Weather, NTP time sync, social features.**
- **ESP32 hardware drivers:** they wait for the board.

## Placeholder art

These sprites were generated by [tools/make_placeholders.py](../tools/make_placeholders.py) from your three sprites:

- **Sleep, sad and sick cats:** face edits of your idle (`Sat`) sprite. Sick also uses paler colours.
- **Body stages 1–4 of every mood:** the sprite squashed horizontally, with the face kept unscaled.
- **All accessory icons and the boss.**

Drawing a real sprite with the same file name into `assets/sprites/art/` replaces its placeholder automatically. See [the style guide](Art/8bit_Pet_Character.md).
