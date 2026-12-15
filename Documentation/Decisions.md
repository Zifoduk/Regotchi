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
| IMU gestures | Thresholds in `platform/esp32/main/board_imu.cpp`. A desk tap is ignored if the screen was touched at the same moment | Tapping the screen also jolts the device | Provisional: tune on the device |
| Colour depth | RGB565 (16-bit) | What the AMOLED panel uses, so the simulator shows the same colours | Default |
| Sprite storage | Indexed colour compiled into the firmware: each sprite has its own palette, I4 (up to 16 colours, 8 KB per 128×128 sprite, 246 KB for the current 42) with automatic fallback to I8 or ARGB8888 for sprites with more colours ([tools/png2c.py](../tools/png2c.py)). LVGL decodes each to full colour once and caches it (`LV_BIN_DECODER_RAM_LOAD`) | 8× smaller than ARGB8888 (was 1.9 MB) and looks identical. RAM_LOAD is needed: without it, scaled sprites draw wrongly | Decided |
| Sprite scaling | 128×128 art drawn at exactly 2× (256×256 on screen), no smoothing | Integer scaling keeps the pixel art crisp | Default |
| Fonts | LVGL's built-in Montserrat (14, 16, 20, 28, 48) | Available immediately. A pixel font would suit the art better later | Provisional |
| Save format | Plain text, one record per line | Easy to read and edit while testing. On the device it goes into flash (NVS) | Default |
| Save timing | 2 s after any change | Few writes (flash wear) without losing much on power loss | Default |
| Architecture | Game rules (`src/game`) have no graphics or hardware code; the UI reads them; hardware sits behind `hal::Platform` | Rules are unit-tested; only `platform/` changes for the ESP32 | Default |

## Screen and UI

| Decision | Choice | Why | Status |
| :--- | :--- | :--- | :--- |
| Background | Pure black | AMOLED: black pixels are off, which saves power | Default |
| Sprite backdrop | A dark plum disc (`#2A2330`) behind every sprite | The art's black outlines disappear on a black background | Default |
| Navigation | Home is the main screen. Swipe right for the "doing" pages (Tasks, then Activity, then Weigh-in); swipe left for settings (Alarm, then Settings). Order: Weigh-in · Activity · Tasks · **Home** · Alarm · Settings | Daily actions don't need a swipe at all; the further a page is from Home, the less often it's needed | Default |
| Weight plan page | Below Weigh-in (swipe up) | Weigh-in and the plan belong together without adding another page to the row | Default |
| Page dots | Orange for the doing pages, pink for Home, grey for settings | Shows which side you are on | Default |
| Water on Home | Round button left of the cat: one tap = one glass | Lowest possible friction for the most frequent action | Default |
| Vitamins on Home | Round button right of the cat: one tap takes the next untaken dose. It shows the dose time, turns green with "DUE" when it's time, and a tick when all are taken | Same as water | Default |
| Undo | Water, vitamins and tasks show a toast with an **Undo** button for 4 s. Only the latest action can be undone | One tap is easy to hit by mistake; undo is cheaper than a confirmation | Default |
| Home chip | Under the date: the running activity timer ("▶ Walk 12:07", tap to open it), otherwise the next task ("Next: Call mum 17:00", tap to open Tasks) | The two things that need attention soonest | Default |
| Progress | A sheet opened by tapping the status line at the bottom of Home (level, XP, coins, streaks, today's totals, quests, boss, bond). Tap to close; closes itself after 15 s | Glanceable without a page of its own | Default |
| Overlays | Progress, New task and the ringing alarm cover the whole screen; swiping is disabled while one is open | Keeps one thing on screen at a time | Default |
| Home ring | 4 arcs (water blue, vitamins green, activity orange, tasks purple), gap at the bottom for the page dots | One glance shows the whole day | Default |
| Notifications | A pink "toast" at the top, 2.6 s each (4 s with Undo), queued. It covers the page title or clock briefly | Never covers the cat | Default |
| Brightness | Settings has 4 levels: 100, 160, 210, 255 (of 255). Default 4 | — | Default |
| Dimming | After 20 s untouched: brightness 70/255 by day, 16/255 at night, whatever the setting. Never fully off | AMOLED always-on display; burn-in risk is low because the cat bobs | Default |
| Auto-return | Back to the home screen after 60 s untouched | The cat is the point | Default |
| Petting | Stroke across the cat (about 140 px of finger movement) | A plain tap makes the cat hop, so pets need a stroke | Default |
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
| Activity is timed live | Pick a type (Walk, Weights, Dance, Other; the last one used is preselected), press **Start**, and the timer runs while you do it. **Pause/Resume**, **Finish** saves it. There is no way to type in minutes afterwards | Asked for: activity must be real time, not a number entered after | — |
| Discard | Only while paused: **Hold to discard** (a tap only explains). Replaces "Stop" | A plain Stop button next to Finish would lose a workout by accident | — |
| Shortest session saved | 1 minute; shorter is discarded with a message | Stops accidental starts counting | Default |
| Forgotten timer | A session auto-pauses at 4 h ("Timer paused" toast). A pause left for 30 min finishes the session automatically | A forgotten timer can't farm rewards or block the next session | Default |
| Which day it counts for | The day the session started, even if it ends after 04:00 | — | Default |
| Activity rewards | Per minute: 1 XP (at most 90 activity XP a day), 1 coin per 5 min, 1 boss damage | Rewards time, with a cap so very long sessions don't dominate | Default |
| Vitamins | One: "Multivitamin" at 09:00; the time is set in Settings (15-minute steps). Several doses are supported by the rules, and the Home button takes them in order | Default |
| Tasks | Up to 4 shown per day, above a **+ New task** button. Tap a task to complete it (with Undo); tap a completed task to reopen it. Tasks without a date show until done; overdue tasks carry over | Default |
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
| Weigh-in cadence | Required at least every 7 days; reminder at 08:00 when due | The spec says weekly | Default |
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
| Chart | Plan line (grey) and 7-day average (pink), from the plan start, at most the last 6 weeks plus 1 week ahead | Fits the round screen | Default |

## Settings

Settings is a scrolling list on the far right page. The weight goal is in Settings rather than on Weigh-in, so the weigh-in itself stays one step.

| Setting | Range | Default |
| :--- | :--- | :--- |
| Water goal | 4–16 glasses | 8 |
| Activity goal | 10–120 min in 5 min steps | 30 |
| Vitamin time | 15-minute steps | 09:00 |
| Weight goal | 0.5 kg steps (set after the first weigh-in) | 90 % of the first weigh-in |
| Plan by | Weekly pace / Target date | Weekly pace |
| Pace / target date | 0.1 kg steps / 1-week steps | 0.5 kg a week |
| Sound | On / off | On |
| Brightness | 1–4 | 4 |
| Focus trip length | 5–60 min in 5 min steps | 25 |
| Reset game | Hold the button | — |

## Gamification

| Decision | Value | Status |
| :--- | :--- | :--- |
| Rewards (XP / coins / boss damage) | Glass 5/1/5 · Vitamin 10/2/10 · Activity per minute (see Trackers) · Task 15/3/15 · Weigh-in 10/2/15 · Quest 25/10/0 · Focus 30/15/25 · Plan week 40/20/30 | Default |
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
| Focus expedition | 25 min by default, set in Settings (lay the device face down). Finishing gives coins and XP; picking it up early gives nothing | Default |
| Desk tap | Logs one glass of water | Default |
| Shake | Plays with the cat (counts as a pet) | Default |

## Not built yet

These are in [Idea.md](Idea.md) but not in this first version:

- **Shop and room decoration:** coins are earned but can't be spent yet.
- **Collectibles and mystery gifts.**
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
- **All accessory icons and the boss.**

Drawing a real sprite with the same file name into `assets/sprites/art/` replaces its placeholder automatically. See [the style guide](Art/8bit_Pet_Character.md).
