# Decisions

Every choice made with default values while building the first version. Each one can be changed.

- **Game-balance numbers** live in [src/game/balance.hpp](../src/game/balance.hpp). Change the number there and update this file.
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
| Build system | CMake (desktop); ESP-IDF v5.5 for the board (`platform/esp32`) | Waveshare's board package and examples are ESP-IDF, tested on v5.5 | Default |
| Board drivers | Waveshare's `esp32_s3_touch_amoled_1_75` package (display, touch, LVGL task, speaker) and `qmi8658` (IMU); the RTC (PCF85063) is read directly | Vendor-maintained pin maps and panel init | Default |
| Clock on the board | The RTC keeps local time. With Wi-Fi (Settings > Wi-Fi, up to 5 remembered networks kept in flash) it is set from the internet (SNTP) about once an hour, using the UK timezone rule so daylight saving is automatic. Without Wi-Fi: set from the PC over USB, or the build time if the RTC lost power | Networks are chosen on the device, not over USB. Change `kTimezone` in `platform/esp32/main/board_wifi.cpp` for another country | Decided |
| IMU gestures | Thresholds in `platform/esp32/main/board_imu.cpp` | — | Provisional: tune on the device |
| Colour depth | RGB565 (16-bit) | What the AMOLED panel uses, so the simulator shows the same colours | Default |
| Sprite storage | Indexed colour compiled into the firmware: each sprite has its own palette, I4 (up to 16 colours, 8 KB per 128×128 sprite, 246 KB for the current 42) with automatic fallback to I8 or ARGB8888 for sprites with more colours ([tools/png2c.py](../tools/png2c.py)). LVGL decodes each to full colour once and caches it (`LV_BIN_DECODER_RAM_LOAD`) | 8× smaller than ARGB8888 (was 1.9 MB) and looks identical. RAM_LOAD is needed: without it, scaled sprites draw wrongly | Decided |
| Sprite scaling | Icons drawn at exactly 2×. The cat is stored ready-made at 192×192 (1.5× the 128 px art) for Home and the alarm (and 128×128 for Activity and the morning card), resized by `png2c.py` with nearest-neighbour, no smoothing | 192 px leaves room for the rest of the redesigned Home. Nearest-neighbour keeps the pixels sharp and the palette small (I4); smoothing would add hundreds of colours | Default |
| Fonts | LVGL's built-in Montserrat (14, 16, 20, 28, 48) | Available immediately. A pixel font would suit the art better later | Provisional |
| Save format | Plain text, one record per line | Easy to read and edit while testing. On the device it goes into flash (NVS) | Default |
| Save timing | 2 s after any change | Few writes (flash wear) without losing much on power loss | Default |
| Architecture | Game rules (`src/game`) have no graphics or hardware code; the UI reads them; hardware sits behind `hal::Platform` | Rules are unit-tested; only `platform/` changes for the ESP32 | Default |

## Screen and UI

| Decision | Choice | Why | Status |
| :--- | :--- | :--- | :--- |
| Background | Pure black | AMOLED: black pixels are off, which saves power | Default |
| Sprite backdrop | A dark plum disc (`#2A2330`) behind every sprite | The art's black outlines disappear on a black background | Default |
| Navigation | Home is the main screen. Swipe right for Activity, then Weigh-in; swipe left for the work pages (Tasks, then Focus), then settings (Alarm, then Settings). Order: Weigh-in · Activity · **Home** · Tasks · Focus · Alarm · Settings | Daily actions don't need a swipe at all; the further a page is from Home, the less often it's needed. Asked for: Home > Tasks > Focus, so the work pages sit together on one side | Asked for |
| Weight plan page | Below Weigh-in (swipe up) | Weigh-in and the plan belong together without adding another page to the row | Default |
| Page dots | Orange for the doing pages, pink for Home, grey for settings | Shows which side you are on | Default |
| Water on Home | Round button left of the cat: one tap = one glass | Lowest possible friction for the most frequent action | Default |
| Vitamins on Home | Round button right of the cat: one tap takes the next untaken dose. It shows the dose time, turns green with "DUE" when it's time, and a tick when all are taken | Same as water | Default |
| Undo | Water, vitamins and tasks show a toast with an **Undo** button for 4 s. Only the latest action can be undone | One tap is easy to hit by mistake; undo is cheaper than a confirmation | Default |
| Home chip | Under the date: the running activity timer ("▶ Walk 12:07", tap to open it), otherwise the next task ("Next: Call mum 17:00", tap to open Tasks) with a **✓** button beside it that completes that task (with Undo) | The two things that need attention soonest | Default |
| Progress | A sheet opened by tapping the status line at the bottom of Home (level, XP and what the next level unlocks, coins, streaks, today's totals, quests, boss, bond) or the boss. A **Shop** button goes to the Shop; a tap anywhere else closes it; closes itself after 15 s | Glanceable without a page of its own | Default |
| Cat page | Above Home: pull down. A pull-tab at the top of Home ("v (heart) 68 v": the cat's health between two arrows that dip every 4 s) shows it is there; it turns red and flashes while the cat is sick, and in quiet hours it reads "v (moon) (heart) 68": the moon badge sits after the left arrow with the heart on its right, the tab moves right to keep the moon centred, and the right arrow goes so it stays inside the round screen. Tapping the tab, or the mood icon by the cat (the scale and dumbbell still open their own pages), opens it too. An up arrow at its bottom points back to Home. The mood and what caused it (or "Weigh in" while a weigh-in is overdue), then the four stats as bars, health first. Each says what is behind it, good (green tick) or bad (warning), and what would raise it, e.g. "Every dose for 4 days to get well" | Asked for: a sick or sad cat should say why and how to fix it, one pull away from Home, with an obvious sign. Above rather than below Home, because the Shop is below | Default |
| Shop page | Below Home (swipe up; swipe down above or below the list to go back), and the Shop button on Progress. A scrolling list of every room item with its rarity (outline grey, blue or gold) and spot; the right side says what a tap does: the price (red if you can't afford it), "Lv 8" while locked, "Gift only" for legendary items, "Place" or "In room" once owned. Buying shows an Undo toast | The room is part of Home, so its shop sits right under it, out of the way of the doing pages | Default |
| Room on Home | Four spots over the background picture: one on the wall either side of the date, one on the floor left of the cat, and a rug under the cat that is wider than it, so its ends show. Items are drawn behind the cat and hidden on the always-on face. A bought, gifted or looted item goes straight into its spot if that is empty | Progress is visible at a glance without opening anything; Home has no room for more spots without covering the buttons | Default |
| Boss on Home | This week's boss stands in the bottom-right corner with a small HP bar, more battered below 2/3 and 1/3 of its HP (`boss_sprite()`). Every reward with boss damage fires a red "-5" from the cat into it and it flinches. Gone once beaten, until Monday. Tap it to open Progress | Makes every logged habit visibly hurt something | Default |
| Mystery gift on Home | A wrapped present on the floor at the cat's feet that hops every 2 s while one is waiting. Tap it to open it: it wobbles, flashes and the item pops out over a gold "Mystery gift!" banner | A surprise to come back for; opening it is the fun part, so it waits for a tap | Default |
| Overlays | Progress, New task, the ringing alarm and the daily ceremonies cover the whole screen; swiping is disabled while one is open | Keeps one thing on screen at a time | Default |
| Home markers | A streak flame left of the cat with the streak's length under it (hidden with no streak), and 3 quest pips under the date that fill as today's quests are done. Tapping either opens Progress. Hidden on the always-on face | The game stays in sight instead of in a menu | Default |
| Streak flame sizes | Small for 1–2 days, medium for 3–6, large from 7 (`flame_sprite()` in `widgets.cpp`) | Grows visibly in the first week; 7 is when the first streak freeze is earned | Default |
| Celebrations | Quest: sparkles burst from the cat (plus its pop-up). Level-up: a gold banner and a shower of coins. Perfect Day: a pink banner and confetti in the four habit colours. Boss beaten: the boss shakes, a white flash, a red "K.O." banner, and it falls away. Weight milestone and plan week on target: a green banner and floating hearts. Each has its own tune. They queue and play one at a time (1 s for a quest, 2.8 s for the rest), above everything, and take no touches. While dimmed, a plain pop-up instead (`celebration.cpp`) | A level-up, a Perfect Day and a boss kill each feel different from logging a glass of water | Default |
| Home ring | 4 arcs (water blue, vitamins green, activity orange, tasks purple), gap at the bottom for the page dots, which sit in that gap on the ring's middle line, following its curve | One glance shows the whole day | Default |
| Notifications | A pink "toast" at the top, 2.6 s each (4 s with Undo), queued. It covers the page title or clock briefly | Never covers the cat | Default |
| Brightness | Settings has 4 levels: 100, 160, 210, 255 (of 255). Default 3 (`kDefaultBrightness`) | Full brightness wears an AMOLED fastest; 210 is still bright on a desk | Default |
| Battery | A small battery symbol and percentage right of the date on Home (not above the clock: the quiet-hours moon sits there): grey, red at 15% or less (`kBatteryLowPercent` in `home.cpp`), a lightning bolt while plugged in. Hidden with no battery and on the always-on face. Read from the AXP2101's fuel gauge every 5 s | One glance tells you when to charge it, without taking room from the clock or the cat. The date and battery are centred together, so the date stays centred when there is none. Not on the always-on face, so it adds nothing that stays lit for hours | Default |
| Battery log | A sample every 5 min, the last 2 days (576 samples) kept in flash in 48 one-hour blocks; extra samples at start-up and when USB power comes or goes. Each sample has the battery voltage in 6 mV steps, in a spare byte. Board only, not in the game save | 5 min is about 1% of charge with the screen on, fine enough to see the drain. In flash so it survives the battery running flat; one small block rewritten per sample keeps flash wear tiny. Kept out of the game save so it can't affect it. The voltage is there because the AXP2101's percentage proved badly uneven (the 20–50% band went by in under 3 h, the last 20% took over 10 h); the voltage gives a check on it and a current in mA. One byte keeps the 8-byte sample, so old logs still read | Default |
| Battery screen | Settings > Battery: the last 24 h of the log as a chart (pink on battery, green charging, a point per 15 min), and the time left = charge now / the average drain over all the time on battery in the log (needs 1 h of it first). Also how long a full charge lasts | Averaging over the whole log mixes screen-on, dimmed and off time as the device is really used, so the estimate is steady rather than jumping each time the screen wakes | Default |
| Dimming | After 20 s untouched (`kScreenDimAfterSec`): brightness 70/255 by day and 4/255 in quiet hours, 22:00 -> 09:00 (`kScreenDimLevelDay/Night`), whatever the setting. The screen shows the always-on face: no background pictures, rings, buttons, chip, status line or page dots; only the cat, its icon and a grey clock that moves to a new spot every minute | AMOLED burn-in comes from bright pixels that stay the same for hours. The clock, rings and buttons never move, and white wears the panel fastest. The day level was far too bright in a dark bedroom; 4 is about 2% on the panel (the board takes whole percents). Quiet hours, not the cat's 23:00 bedtime, so it is dark from the moment the moon shows | Default |
| Pixel shift | While dimmed, the whole screen moves round a 3 × 3 grid of spots up to 3 px from centre (`kPixelShiftPx`), one step a minute (`kPixelShiftEveryMin`) | Spreads the wear so no pixel draws the same edge all day; too small to notice | Default |
| Screen off | Fully off after 10 min untouched at night (`kScreenOffAfterMin`), and whenever it lies face down. A touch or picking it up wakes it | It shows nothing anyone sees for 8+ hours a night; off is the only state with no wear at all | Default |
| Wake for pop-ups | The ringing alarm and reminder pop-ups (water, vitamins, tasks, weigh-in, activity, the 4-hour activity cap, the end of a focus trip) light the screen up as if touched, unless it lies face down | Reminders must be seen; the always-on face would hide them. Reminders never come in quiet hours, so this doesn't light up the night | Default |
| Auto-return | Back to the home screen after 60 s untouched; during a focus session, back to the Focus page instead | The cat is the point, but during a session the busy sign is what the people around the desk need to see | Default |
| Home after a session | When an activity finishes (Finish, or a forgotten pause finishing it) or a focus session ends (Stop, Done in the last check-in, or the last round ending with no check-in to show), the device goes to Home straight away | Home is where the cat shows what its expedition brought back; staying on a finished timer has nothing left to do | Default |
| Petting | Stroke across the cat (about 140 px of finger movement) | A plain tap makes the cat hop, so pets need a stroke | Default |
| Units | kg, litres, 24-hour clock | Matches a UK/EU user. Could become a setting | Default |
| Sounds | Short square-wave chiptunes (tap, drink, reward, fanfare, reminder, alarm, purr, and quest, levelup, perfect and knockout for the celebrations) | Matches the 8-bit style | Default |
| Reminder sound | Every reminder (water, vitamins, weigh-in, activity, tasks) plays its own rising three-note chime, `notify`, with its own volume (Settings > Reminders, default 100 %) | Asked for: a separate notification sound, so a reminder is told apart from a reward | Default |
| Ignored reminders | The button or ring for it flashes about once a second (water: the blue button, blue ring and glass icon; vitamins: the green button and ring; weigh-in: the scale icon; activity: the orange ring on Home and on the Activity page). An overdue task flashes red on the Tasks page and on the Home chip | Asked for | — |

## Time

| Decision | Value | Why | Status |
| :--- | :--- | :--- | :--- |
| Day rollover | 04:00, not midnight | A glass of water at 01:00 still counts for "today" | Default |
| Night (cat sleeps) | 23:00–07:00 | Typical sleep window; the ringing alarm wakes the cat | Default |
| Quiet hours | 22:00–09:00 every day: no reminders, no sounds except the alarm, and nothing counts as "ignored". A reminder set inside quiet hours waits until 09:00; one set at 22:00 or later never goes off | Asked for: a global sleeping time | Decided |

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
2. A reminder ignored (see Trackers) → its own sad face: thirsty (water), unwell (vitamins), heavy (weigh-in),
   restless (activity), checked in that order
3. Health below 40 → sick
4. Every task on today's list done (at least one) → happy, for the rest of the day
5. Average below 40, or any stat below 15 → sad
6. Average 75 or more → happy
7. Otherwise → idle

Short reactions (drinking, pills, activity, rewards) override this for 2–3 s; a finished task for 4 s (happy, with a
tick, a heart and a hop).

## Trackers

| Decision | Value | Status |
| :--- | :--- | :--- |
| Water goal | 8 glasses × 250 ml = 2 L | Default |
| Water reminders | On the hour, every hour from 09:00 to 21:00, while under the goal. Only in the first 15 minutes of an hour, so turning the device on at 14:30 waits for 15:00. No glass that hour within 15 minutes: the cat is thirsty | Asked for | Default |
| Bonus glasses | Glasses past the goal earn a bonus reward (8 XP, 2 coins, 8 boss damage) instead of the normal one, for 4 glasses; after that, nothing | Asked for: extra water gives a bonus. The cap stops reward farming | Default |
| Activity goal | 30 minutes a day | Default |
| Activity is timed live | Pick a type (Walk, Weights, Dance, Other; the last one used is preselected), press **Start**, and the timer runs while you do it. **Pause/Resume**, **Finish** saves it. There is no way to type in minutes afterwards | Asked for: activity must be real time, not a number entered after | — |
| Discard | Only while paused: **Hold to discard** (a tap only explains). Replaces "Stop" | A plain Stop button next to Finish would lose a workout by accident | — |
| Shortest session saved | 1 minute; shorter is discarded with a message | Stops accidental starts counting | Default |
| Forgotten timer | A session auto-pauses at 4 h ("Timer paused" toast). A pause left for 30 min finishes the session automatically | A forgotten timer can't farm rewards or block the next session | Default |
| Which day it counts for | The day the session started, even if it ends after 04:00 | — | Default |
| Activity rewards | Per minute: 1 XP (at most 90 activity XP a day), 1 coin per 5 min, 1 boss damage | Rewards time, with a cap so very long sessions don't dominate | Default |
| Vitamins | One: "Multivitamin" at 09:00; the time is set in Settings (15-minute steps). Several doses are supported by the rules, and the Home button takes them in order. A dose untaken an hour after its reminder makes the cat unwell | Default |
| Activity reminder | Daily at a time set in Settings (default 18:00), if the activity goal isn't met. It waits while a timer runs. An hour later, with the goal still unmet and no timer running, the cat is restless | Default |
| Tasks | A scrolling list (up to 20) above a **+ New task** button, in three groups under coloured headings: **Done** (green, kept at the top), **Late** (red) and **To do**; each in time order. A **▼ N more** chip shows while tasks are hidden below, and a small **▲** (no words) while there are more above; tap either to scroll. The list opens scrolled to the bottom each time you come to the page, and jumps to the bottom when a task is added. Tap a task to complete it (with Undo); tap a completed task to reopen it. Tasks without a date show until done; overdue tasks carry over. A task still open 15 minutes after its time flashes red (so does one carried over from an earlier day) | Default |
| Adding tasks | By voice: **+ New task**, hold the mic button and speak. The transcript is turned into a title, day and time; chips fix the day (Today / Tomorrow / No date) and clear the time; **Save** or **Retry** | Default |
| Speech to text | Placeholder: the simulator "hears" a canned phrase (or the text given with the script command `say`). The device backend is still to choose (an on-device model is too big for the ESP32-S3; most likely the recording is sent to a Whisper server over Wi-Fi) | Provisional |
| Understanding a spoken task | Rule-based ([src/game/features/task_parse.cpp](../src/game/features/task_parse.cpp)): today/tonight/tomorrow, "at five", "5:30", "5pm", noon, midnight, morning/afternoon/evening. A bare hour from 1 to 6 means afternoon; "tonight" makes any hour pm. Leading "remind me to", "I need to", "add" are removed | Default |
| Alarm | One alarm, default 07:00 on weekdays, **off** until switched on. Repeat cycles Every day → Weekdays → Weekends. Stroke the cat to stop it; snooze is 9 min; it stops by itself after 10 min | Default |

## Weight (always on, cannot be disabled)

| Decision | Value | Why | Status |
| :--- | :--- | :--- | :--- |
| Average | 7-day rolling mean of daily entries | Smooths daily water-weight swings | Default |
| Starting point | The first weigh-in | No setup needed | Default |
| Goal | 90 % of the first weigh-in; changed in Settings in 0.5 kg steps | A common first target | Default |
| Body stages | 5 (0 = starting shape … 4 = goal reached), evenly spaced between start and goal | — | Default |
| Stage changes | At most one step per day, in either direction | Changes feel gradual | Default |
| Weigh-in cadence | Required at least every 7 days. A reminder goes off every day at a time set in Settings (default 09:00) if you haven't weighed in that day. Not weighed an hour later: the cat looks heavy and its scale icon flashes | The spec says weekly; daily reminders were asked for | Default |
| First weigh-in | Required from day one: the cat holds up a scale until you log one | The feature is mandatory | Default |
| Milestones | Every 1 kg of 7-day average lost: +50 XP, +25 coins | — | Default |
| Best shape | The lowest 7-day average, shown on the Weight page | — | Default |
| One entry per day | Logging again the same day replaces the value without a second reward | Stops reward farming | Default |

## Weight-loss plan

A straight line from the 7-day average at the plan start down to the goal. Shown on the Weight plan page (below Weigh-in) and changed in Settings.

| Decision | Value | Why | Status |
| :--- | :--- | :--- | :--- |
| Starts | At the first weigh-in; restarts from today's average whenever the goal, pace, date or mode changes | Always a fair line from where you are now | Default |
| Pace or date | The user chooses either a **weekly pace** (the goal date is calculated) or a **target date** (the pace is calculated) | Asked for: both | — |
| Default pace | 0.5 kg a week, adjustable in 0.1 kg steps | A commonly recommended steady rate | Default |
| Safety cap | Never faster than 1 % of the start weight a week (at least 0.1 kg). A target date that needs more is moved, with a warning | Rapid loss is unhealthy and would make the cat reward it | Default |
| Comparing with the plan | The 7-day average is compared with the plan line **at the average date of the weigh-ins it includes**, not at today | The average lags behind: someone weighing weekly and exactly on the line would otherwise always look behind | Default |
| On track | Within 0.3 kg of the line counts as on track; more below is "ahead", more above is "behind" | Normal day-to-day swings shouldn't flip the status | Default |
| Plan weeks | Every 7 days from the start. A week ending on or under the line (with tolerance): +40 XP, +20 coins, 30 boss damage, and a toast. The page shows weeks on target out of weeks completed | A weekly win to aim for, matching the weekly weigh-in | Default |
| Chart | Plan line (grey) and 7-day average (pink), with kg and date scales and a "Today" marker. Shows the plan start, or once the plan is older the last 3 weeks plus 3 weeks ahead | Fits the round screen; the scales make the lines readable as numbers | Default |
| Trend | A straight line fitted (least squares) to the weigh-ins of the last 21 days, drawn 3 weeks ahead (gold) and given in kg/week. Needs weigh-ins at least 7 days apart | Shows where you are really heading, without one day's swing deciding it | Default |
| Needed pace | From the 7-day average (at its own date, as above) to the goal on the plan's goal date, drawn 3 weeks ahead (green) and given in kg/week. The text is green when the trend is at least as fast, gold when slower | Being behind means the remaining plan needs a faster pace than the one chosen; this shows how much | Default |

## Settings

Settings is a scrolling list on the far right page. The weight goal is in Settings rather than on Weigh-in, so the weigh-in itself stays one step.

| Setting | Range | Default |
| :--- | :--- | :--- |
| Water goal | 4–16 glasses | 8 |
| Activity goal | 10–120 min in 5 min steps | 30 |
| Vitamin time | 15-minute steps | 09:00 |
| Weigh-in reminder | 15-minute steps | 09:00 |
| Activity reminder | 15-minute steps | 18:00 |
| Weight goal | 0.5 kg steps (set after the first weigh-in) | 90 % of the first weigh-in |
| Plan by | Weekly pace / Target date | Weekly pace |
| Pace / target date | 0.1 kg steps / 1-week steps | 0.5 kg a week |
| Sound | On / off | On |
| Volumes | Alarm, Touch, Effects, Reminders: 0–100 % in 10 % steps | 80, 50, 100, 100 |
| Brightness | 1–4 | 3 |
| Expedition length (minutes of exercise) | 5–60 min in 5 min steps | 25 |
| Reset game | Hold the button | — |

## Gamification

| Decision | Value | Status |
| :--- | :--- | :--- |
| Rewards (XP / coins / boss damage) | Glass 5/1/5 · Vitamin 10/2/10 · Activity per minute (see Trackers) · Task 15/3/15 · Weigh-in 10/2/15 · Quest 25/10/0 · Focus 30/15/25 · Plan week 40/20/30 | Default |
| Water reward cap | Only the first goal + 4 glasses earn rewards; those 4 earn the bonus glass reward (8/2/8) | Default |
| Levels | Level n → n+1 costs 100 × n XP; a level-up gives 20 × new level coins | Default |
| Daily quests | 3 a day from a pool of 8, picked by the date so they're stable all day | Default |
| Perfect Day | All 4 daily goals: +50 XP, the day's coins doubled, 40 boss damage | Default |
| Streak day | 3 of the 4 daily goals (water, vitamins, activity, tasks; no tasks counts as met) | Default |
| Per-habit streaks | Water, vitamins, activity and tasks each have their own | Default |
| Streak freezes | Earn 1 for every 7-day streak, hold at most 2. Used automatically on a missed day | Default |
| Weekly boss | 500 HP, resets on Monday. Rotates: Couch Goblin, Snack Slime, Sofa Dragon, Snooze Ghost. Defeat: +100 XP, +50 coins | Default |
| Bond | +1 per pet (first 10 a day), +2 for the first check-in each day; a new bond level every 50 | Default |
| Life stages | Kitten for < 7 days, Young cat < 30, Adult < 180, then Wise elder | Default; no separate art yet, label only |
| Focus expedition | Starts with the activity timer and runs on its clock (pauses don't count); 25 min by default, set in Settings. Exercising that long finds the treasure; finishing earlier keeps what the checkpoints gave (see Themed expeditions), discarding keeps nothing. Face down no longer starts one, so lying the device down can't earn loot without exercise | Default |
| Themed expeditions (exercise) | Each activity type has its own expedition (`kThemes` in `features/focus.cpp`): Walk a "Nature walk" (checkpoints Park gate, Duck pond, Old oak... "reached", treasure: Hidden treasure, extra: "Extra mile"), Weights an "Iron dungeon" (Dumbbell imp, Kettlebell goblin... "beaten", Champion's belt, "Bonus set"), Dance a "Dance-off" (Shuffle, Spin, Moonwalk... "unlocked", Golden disco ball, "Encore"), Other an "Adventure" (Meadow, Forest... "reached", Treasure chest, "Extra mile"), each in its own colour on the Activity page (green, orange, purple, gold). The trip lasts the whole activity. Checkpoints come every 15 minutes of exercise on a walk (`kCheckpointMinutesWalk`), every 10 for the others (`kCheckpointMinutes`), strictly before the treasure at the end of the trip length (Settings > Expedition); each gives 8 XP / 3 coins / 5 boss damage (`kRewardCheckpoint`). The treasure gives `kRewardFocus` and brings home a souvenir: the theme's next of 6 not found yet (`kSouvenirsPerTheme`), or 10 coins once all are found (`kRewardSouvenirRepeat`). After it, every 15 more minutes is an extra mile: 10 XP / 4 coins / 5 damage (`kExtraMileMinutes`, `kRewardExtraMile`). A personal best (the longest session of that type, kept from finished sessions) beaten mid-session gives 20 XP / 8 coins (`kRewardPersonalBest`), once that best is at least 10 minutes (`kPersonalBestMinMinutes`). Finishing keeps everything; discarding takes all of it back, the souvenir too, and sets no record. Feedback: a green banner with hearts for each checkpoint and extra mile, the gold coin-shower banner for the treasure, then a present opening over a gold banner for the souvenir, a pink confetti banner for a personal best (all wake the screen); the trail's dots turn gold and pop. The idle Activity page shows the chosen type's best and souvenirs found; Home's report lists how far the cat got, extra miles, the souvenir and a new best | Rewards that fit what you are doing feel earned; a walk is slower going than a set of lifts, so its checkpoints are further apart (every 10 minutes felt too frequent on a walk). Extra miles reward going past the target without making the target longer. Souvenirs come in a fixed order so a collection can be completed. Personal bests start counting at 10 minutes so the first short sessions don't throw a party each time. Discard means the session never happened (the undo rule) | Default |
| Focus sessions (pomodoro) | 25 min focus, 5 min break, a 15 min long break after every 4th round, 4 rounds a session (`kPomodoroFocusMin`, `kPomodoroBreakMin`, `kPomodoroLongBreakMin`, `kPomodoroLongBreakEvery`, `kPomodoroRounds`), all set on the Focus page: focus 5–90 min in 5s, break 0–30 min (0 = off), long break 0–60 min in 5s (0 = off), long break every 2–8 rounds, rounds 0–12 (0 = until stopped). No break after the last round. Turning both breaks off runs the rounds back to back. While a round runs the Focus page is a red BUSY sign, in a break a green BREAK one. Dimmed, the sign fills the middle of the screen (the word scaled up 2.2 times) over the round and clock, and the screen dims 5% less than usual (`kScreenDimFocusBoost`). Before a session: "+ Tasks" (always in view), the picked tasks, then Start and Setup; during one "+ Tasks" stays above the tasks too. When the list goes on below, a "▼ N more" chip sits on the right of its bottom edge, and a small ▲ on the top edge once it is scrolled; tap either to scroll (the check-in's list has them too; `scroll_hints()` in `widgets.cpp`). Controls: Pause in orange, Go in green while paused, Skip in orange, Stop in red (the alert red, outlined in white so it stands out on the busy red). Skip and Stop are holds, and a line under them says so. Skip ends a focus round early and goes to the break (the round counts, for the minutes it ran), or ends a break and starts the next round; the last round has no Skip, only Stop. When a round ends mid-session the check-in offers Next (orange: back to the break) and Stop (red, a hold, as on the Focus page); with no open tasks to ask about, there is no check-in. After the last round it offers Continue and Done instead: a tap on Continue adds a round to this session, a hold adds two (`kPomodoroContinueRounds`, `kPomodoroContinueHoldRounds`, up to `kPomodoroSessionRoundsMax` = 24 rounds); after the last round it starts the next one straight away. A line under the buttons says what tap and hold do. After the last round, with no open tasks, the check-in still opens, to offer Continue and "+ Tasks". Continue changes only this session, not the Rounds setting, and isn't offered when rounds are set to no limit. A stopped round doesn't count. The next phase starts when the tick sees the last one end, so a device that was off moves on one phase, not many. Rounds earn nothing of their own beyond the expedition bonuses below; tasks done in a session earn their own task reward too | Classic pomodoro defaults. The sign has to be readable from across the room | Default |
| Focus session expedition | Each session sends the cat on an expedition. Bonuses only with focus rounds of 15 min or more (`kPomodoroBonusMinMinutes`): a focus round run to the end gives 20 XP / 8 coins / 10 boss damage (`kRewardPomodoroRound`); a session task ticked off in a focus round, or in that round's check-in, gives 10 / 4 / 5 (`kRewardPomodoroTask`) on top of the task reward. Breaks earn nothing (a task ticked off in a break outside the check-in gets no bonus). Skipping a focus round takes back every bonus of the session so far and costs 15 XP / 6 coins on top (`kPomodoroSkipPenalty`); skipping a break costs nothing. Stopping keeps the bonuses. The Focus page shows the loot in a gold line at the top, with a line under it once a focus round is skipped ("1 skipped  -15 XP  -6 coins"); there is no combined score, which read as confusing. While Stop is held the loot line turns green and says what is kept (and that the round running won't count); while Skip is held in a focus round it turns red and says what is lost. The stop pop-up repeats what was kept. each bonus flies into it, a round bonus gets the gold coin-shower banner (it wakes the screen), and the hint under Skip says what skipping costs. When the session ends, Home shows a report card (minutes, bonuses, the loot, and the skips on their own line) until tapped. The exercise expedition gets the same card | The 15 min floor stops very short rounds farming bonuses. Rounds only pay when they are run to the end, so leaving a timer running still needs the round to be finished; skipping is the shortcut that would game it, so it costs more than it saves. The check-in counts because it asks about work done in the round | Default |
| Session tasks | Up to 8 tasks a session (`kPomodoroMaxTasks`), picked from today's open tasks, for the whole session or for one round. They are tasks on the main list: ticking one off anywhere ticks it off everywhere and gives the task reward. When a session ends, the done ones leave it and the open ones stay for the next session. After each focus round a check-in asks which of the open ones got done; it only shows outside a focus round, so it never covers the busy sign (with breaks off, at the end of the session) | Picking keeps the Focus page to what the session is for, not the whole day's list. 8 fits the page's short list | Default |
| Shake | Plays with the cat (counts as a pet) | Default |
| Daily ceremonies | The first time someone wakes the screen in each part of the day (a touch or picking it up; a reminder lighting it up doesn't count, so the card never hides the reminder): the morning card (today's 3 quests and the streak) from 07:00 (`kMorningCardStartMin`), the evening wrap-up (the day's goals, quests, coins and the streak flame, which grows if 3 goals are met) from 21:00 (`kWrapUpStartMin`) until the day ends at 04:00, and on Sundays (`kReportCardWeekday`) the week's report card instead of the wrap-up. Nothing from 04:00 to 07:00. The morning card once a day; the evening recap comes back on every wake until dismissed with its own button, also comes up by itself at 21:00 over Home if the screen is on, is titled as yesterday's after midnight, and can be reopened from a small button on Home until 04:00. Never over an overlay left open. Which were shown or dismissed is not saved, so a restart can show today's again | Default |
| Shop prices | Common items 80–150 coins, rare 300–500 (`kItemPrices`). Legendary items are not sold | A few days of habits buy a common item; a rare one takes about a week. A 9-day save had 1,197 coins with nothing to buy, so the first items are cheap | Default |
| Level unlocks | Each sold item comes into the shop at a level: rug 1, plant 2, picture 3, clock 4, scratching post 5, star rug 6, moon poster 7, fish bowl 8, bunting 10. A level-up says what it unlocked, and Progress shows the next one ("Lv 7: Moon poster") | XP always leads to something you can see | Default |
| Mystery gifts | Each quest done has a 30 % chance (`kGiftChancePercent`) of the cat finding a present, and a Perfect Day always brings one, at most 1 a day (`kMaxGiftsPerDay`). Opened, it holds an item you don't own: legendary 5 %, rare 25 %, otherwise common (`kGiftLegendaryPercent`, `kGiftRarePercent`), falling back to any rarity left. Once you own everything it holds 60 coins (`kGiftCoins`). Gifts can bring items before their level | About one gift every day or two keeps it a surprise. Gifts hang off quests, which an undo never takes back, so drinking and undoing can't farm them. What a gift holds is picked when it is opened, so it can't be re-rolled | Default |
| Boss loot | A beaten boss drops a rare or legendary item you don't own (none once you have them all), shown as "Boss loot!" | Beating the boss is the week's big win, so it gives something the shop doesn't sell | Default |
| Report card grade | The share of the week's daily goals met (from Monday, or from adoption day): A from 85 % (`kGradeAPercent`), B from 70 %, C from 50 %, otherwise D. There is no F | Default; kind, as Idea.md's "No shame" asks |

## Not built yet

These are in [Idea.md](Idea.md) but not in this first version:

- **Hats, room backgrounds and idle animations as level unlocks:** levels only unlock room items so far.
- **The "best shape" plaque** as a room item.
- **Mini-games, cat dreams, photo album, seasonal events.**
- **Speech-to-text backend** for voice tasks (the simulator uses canned phrases).
- **Companion web page:** naming several vitamins, longer history charts, editing tasks.
- **Weather and social features.** (Wi-Fi and NTP time sync are built; see the Technology table.)
- **Tuning on the real board:** the ESP32 drivers (display, touch, speaker, IMU, RTC, Wi-Fi) are written, but the IMU
  thresholds, memory use, drawing speed and volume still need checking in daily use.

## Placeholder art

These sprites were generated by [tools/make_placeholders.py](../tools/make_placeholders.py) from your three sprites:

- **Sleep, sad and sick cats:** face edits of your idle (`Sat`) sprite. Sick also uses paler colours.
- **Body stages 1–4 of every mood:** the sprite squashed horizontally, with the face kept unscaled.
- **All accessory icons and the boss**, including the three sizes of streak flame (`icon_flame_1` to `_3`).

Drawing a real sprite with the same file name into `assets/sprites/art/` replaces its placeholder automatically. See [the style guide](Art/8bit_Pet_Character.md).
