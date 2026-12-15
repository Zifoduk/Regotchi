# Desk Tamagotchi: Product Idea

## Main idea

A circular desk Tamagotchi-style device with a pixel cat whose health, mood and body reflect the owner's real habits. Drink water and the cat is happy. Skip vitamins and it sulks. Your weight trend shapes the cat's body.

## Components

- Waveshare 1.75" round AMOLED touchscreen ESP32-S3 (466×466 display, touch, IMU, RTC, mic, speaker; check these against the board revision)
- Case design is deferred for now

## Features

1. Sprite cat
2. Tasks
3. Water tracker
4. Activities tracker
5. Average weight tracker for weight loss (always on, cannot be disabled)
6. Vitamin pill reminder
7. Alarm
8. Clock

---

## 1. Core loop: the cat reflects you

| Cat stat | Driven by | Visible effect |
| :--- | :--- | :--- |
| Hydration | Water tracker | Droopy ears or dry tongue when low; shiny coat when full |
| Energy | Activity tracker | Sleepy and sluggish or bouncy |
| Health | Vitamins | Sniffles or sick sprite when doses are missed |
| Mood | Tasks completed | Happy, neutral or grumpy face |
| Body shape | Weight trend | Body size changes (Fat ↔ Fit sprites) |
| Bond | Petting, daily check-ins | Hearts and purring, plus unlocks (see gamification) |

**No death.** The cat can get sick, grumpy or sleepy, but it always recovers once you're back on track.

### Weight (mandatory)

Weight tracking is a core part of the product and cannot be turned off.

- The cat's body follows your **7-day rolling average**, not a single weigh-in, so daily fluctuations don't swing it around.
- There are **5 body stages** from round to athletic. The cat moves one stage at a time, with a short transformation animation.
- Stages are measured relative to your **starting weight and goal weight**, so the cat shows progress toward your goal rather than an absolute number.
- **Weigh-in cadence:** at least once a week, with a daily reminder at a time you choose. If you miss the weekly weigh-in, the cat holds up a scale and some stats decay faster until you log one. If you ignore the daily reminder for an hour, the cat looks heavy and sad and its scale icon flashes.
- **Milestones:** each kg (or 1% of body weight) lost triggers a celebration and a reward.
- **Weight-loss programme:** a calculated plan from your starting weight to your goal. Choose either a weekly pace (the goal date is worked out) or a target date (the pace is worked out, capped at a safe 1% of body weight a week). The plan page shows how much to lose by the end of this week, whether you're on track, ahead or behind, a chart of your average against the plan line, and how many weeks you've hit the target. Each week on target earns a reward.

## 2. Feature interactions

- **Home first:** everyday actions happen on the main screen without swiping. Water and vitamins are one-tap buttons beside the cat, with an Undo toast in case of a mistaken tap.
- **Water:** tap the water button and the cat drinks. A tap on the desk (detected by the IMU) also logs a glass.
- **Vitamins:** at reminder time the vitamin button turns green and the cat holds up a pill bottle; one tap confirms it.
- **Reminders:** water every hour from 09:00 until the goal is met; vitamins, the weigh-in and activity once a day at
  times set in Settings; each task at its due time. Reminders have their own chime and volume. Quiet hours run
  from 22:00 to 09:00: no reminders and no sound except the alarm.
- **Ignored reminders:** the cat gets sad in its own way (thirsty, unwell, heavy, restless) and the matching button
  or ring flashes, until you do it. Water counts as ignored after 15 minutes, the others after an hour. A task
  15 minutes past its time flashes red.
- **Alarm:** the cat wakes you with a chiptune meow and stays sleepy until you pet it.
- **Activity:** a live timer you run while you exercise (Walk, Weights, Dance, Other) with Pause, Resume and Finish. Minutes can't be typed in afterwards, so the activity is real. Discarding needs a hold so it can't happen by accident.
- **Clock:** the idle screen is a watch face with the cat living in it. It has day and night cycles, and the cat sleeps at night.
- **Round UI:** the outer ring shows progress arcs (water, vitamins, activity, tasks), with the cat in the centre. Pages for doing things (Tasks, Activity, Weigh-in) are to the left of Home; settings and the alarm are to the right. Progress opens as a sheet from Home.

## 3. Tasks

- Tasks are added **by voice**: press + New task, hold the mic and say "call mum tomorrow at five". The device works out the title, day and time, and you confirm. The speech-to-text backend is still to be chosen (likely a Whisper server over Wi-Fi); the simulator uses canned phrases for now.
- Longer editing can still happen on the web config page.
- The device shows a short daily list (up to 4 items). Tap a task to complete it, and the cat celebrates.
- Tasks can have an optional due time, and the cat reminds you when one is due.
- Completed tasks feed the cat's Mood stat and the task progress ring.

## 4. Gamification

### Progression

- **XP and levels:** every logged habit earns XP, and levels unlock items and features.
- **Life stages:** kitten → young cat → adult → wise elder, reached over weeks of consistent use.
- **Personality traits:** these develop from your habits. Lots of activity makes an "athletic" cat; perfect task days make a "tidy" cat. Each trait unlocks unique idle animations.
- **Bond level:** grows with petting and daily check-ins. At higher bond levels the cat greets you, follows your finger and brings you gifts.

### Currency and collection

- **Fish coins:** earned from habits and spent in an in-device shop.
- **Shop:** hats, collars, furniture, room backgrounds and treats.
- **Room decoration:** the cat's home fills up over time, giving a visible sense of progress.
- **Collectibles:** a fish encyclopedia, sticker album or toy collection, with common, rare and legendary rarity tiers.
- **Mystery gift:** the cat sometimes brings you a surprise item. This variable reward is what keeps people checking in.

### Daily and weekly goals

- **Daily quests:** 3 small rotating goals, such as "drink 2 glasses before noon" or "finish a task before lunch".
- **Perfect Day:** hitting every goal triggers a combo bonus, a special animation and double coins.
- **Streaks:** per-habit streaks, plus an overall streak with fire effects.
- **Streak freeze:** earn or buy one to protect a streak on a sick day. This stops one bad day from ending engagement.
- **Weekly boss:** a pixel monster (for example the "Couch Goblin") whose HP drops as you complete habits. Defeat it by Sunday to win loot.
- **Weekly report card:** on Sunday the cat presents your stats and a grade.

### Weight-specific rewards

- A milestone badge for each kg or % lost.
- **Unlockable outfits** that only fit the cat in the fitter body stages, a visible reward for progress.
- **"Best shape" trophy:** your lowest 7-day average is recorded on a wall plaque in the cat's room.

### Surprise and delight

- **Random events:** a stray kitten visits, a butterfly appears, it rains outside the window (linked to real weather).
- **Cat dreams:** while the cat sleeps at night, a thought bubble shows a dream about the day's achievements.
- **Photo album:** milestones automatically save a "photo" of the cat that you can browse later.
- **Seasonal events:** Christmas, Halloween, the adoption birthday, plus limited-time items.
- **Mini-games:** tilt-to-catch-fish (IMU) and tap rhythm, which earn treats.

### Focus mode (Pomodoro)

- Lay the device face down to start a focus timer. The cat goes on an **expedition** and comes back with loot when the timer ends.
- Picking the device up early makes the cat come home empty-handed.

### Social (later)

- Friends' devices connect over Wi-Fi. Cats can visit each other, and friends can see each other's streaks.
- Co-op weekly boss with a partner.

### Reminder rewards and penalties (idea, not built)

The reminders and the "ignored" sad faces are built (see section 2). The gamification on top of them is not yet.
The idea: answering a reminder quickly is rewarded, and the longer one is ignored, the worse the outcome.

- **Quick response bonus:** extra XP or coins for logging soon after a reminder (for example within 5 minutes),
  shrinking the longer you wait.
- **Growing cost of ignoring:** each reminder left undone costs more the longer it sits: a little mood or bond at
  first, then XP or coins, then health for the boss fight (the weekly boss heals a little).
- **Per habit:**
  - **Water:** each hourly reminder answered adds to a "hydration combo"; each ignored hour breaks it and costs a
    little more than the last.
  - **Weigh-in:** weighing in within the hour keeps a "daily weigh-in" streak; the cost grows with each hour missed.
  - **Vitamins:** taking a dose within the hour keeps the vitamin streak "on time"; late doses still count but earn
    less, and more so the later they are.
  - **Activity:** starting within the hour of the reminder earns a "showed up" bonus; ignoring it lowers energy
    faster the longer it goes on.
  - **Tasks:** finishing a task before or on time earns a bonus; a task that sits overdue earns less the longer it is
    late.
- **Bonus water:** glasses past the goal already earn a bonus reward; this could grow into a "hydration hero" quest
  or badge.
- **Keep it kind:** this must sit with "No shame" below. Penalties should be small, capped each day, never touch
  streak freezes, and stop during quiet hours and sick days.

### Positive outcomes for tasks

Finishing tasks should feel good straight away, not only add to a number on the Progress sheet.

- **Built:** each finished task makes the cat celebrate for a few seconds (happy face, tick, heart and a hop), and
  once every task on today's list is done the cat stays happy for the rest of the day. Tasks can be ticked off from
  Home with the ✓ beside the "Next:" chip.
- **Clear the list (idea, not built):** finishing every task of the day earns a one-off bonus (XP, coins and boss
  damage), with a toast and its own small celebration. Only once a day, and only with at least 2 tasks on the list,
  so adding one task and ticking it straight off can't farm it. Undoing a task takes the bonus back (the undo rule).
- **Later:** cleared days count towards the "tidy" personality trait and a "list cleared" streak, and a task done
  on time adds a little extra (see the Tasks line under "Reminder rewards and penalties" above).

### Comeback design

- **No shame:** after missed days, the cat is happy to see you again and offers a "welcome back" bonus quest instead of a punishment.

### Making it visible (gamification v3)

**The problem:** XP, levels, coins, streaks, quests, the weekly boss, bond and focus expeditions are all built, but they are easy to forget.

- **Rewards can't be spent.** Coins pile up with nothing to buy, levels unlock nothing, and bond does nothing. A number that only goes up stops mattering after a few days.
- **They are hidden.** Quests, the boss, the streak and bond all sit in the Progress overlay. Home only shows a small status line ("Kitten - Lv 1 - 3 coins").
- **Every big moment looks the same.** A level-up, a Perfect Day, a boss kill and a finished quest all play the same sparkle and hop, much like drinking a glass of water does.
- **The game never comes to you.** The day closes silently at 04:00 and the week rolls over with no ceremony.

**The fix:** give every reward a use, and keep the game on the Home screen instead of in a menu.

1. **The cat's room and shop (the coin sink).** The Home background becomes the cat's room, which fills up over time: a rug, a plant, a scratching post, a window, and the "best shape" plaque. Coins buy items in a shop page. The room is always on screen, so progress is visible at a glance. Boss loot and mystery gifts are also room items.
2. **Levels unlock things.** Each level unlocks a shop item, a hat, a background or a new idle animation. The Progress sheet shows what comes next ("Next at Lv 6: scarf"), so XP always leads to something.
3. **The boss on the Home screen.** The weekly boss stands small in a corner of the scene. Each logged habit fires a "-5" from the button into the boss, and it looks more battered as its HP drops. When it is defeated, it plays a knock-out animation and drops a room item.
4. **Daily ceremonies.** These fix the forgetting, because the game comes to you:
   - **Morning card:** the first time the device wakes each day, the cat presents today's 3 quests full-screen, and you tap to accept them.
   - **Evening wrap-up:** goals met, coins earned, and a streak flame that grows.
   - **Sunday report card:** a grade, plus the boss result (see "Weekly report card" above).
5. **Always-visible markers on Home.** A streak flame beside the cat that grows with the streak length, and 3 quest pips under the clock that fill as quests are done.
6. **Distinct celebrations.** Each big moment gets its own animation and sound, so a level-up, a Perfect Day and a boss kill each feel different from logging a glass of water.
7. **Mystery gifts.** Now and then, after a habit is logged, the cat drops a wrapped present holding a common, rare or legendary room item. This unpredictable reward is what keeps people checking in.

**Build order:** start with 4, 5 and 6. They are quick, need no change to saved data, and fix the forgetting straight away. Then build 1 and 2 together as the main piece, followed by 3 and 7. Where this fits among the other remaining work is in "Order for finishing the product" in section 7.

**Notes:**

- **Art is the bottleneck.** Only 3 cat sprites exist today. The room, the items, the boss damage states and the ceremony screens all need art. Placeholders can stand in while the logic is built.
- **Saved data.** Owned items, placed items and unlocks (1, 2, 7) are new saved state, so `state.hpp` and `save.cpp` must follow section 5 of the coding rules. Items 3 to 6 mostly use data that is already saved.
- **Numbers.** Prices, unlock levels and gift odds go in `balance.hpp`, explained in `Decisions.md`.

## 5. Hardware use

- **IMU:** pick up to wake, shake to play, face down starts focus mode.
- **RTC:** reminders and alarms work offline.
- **Speaker:** chiptune sound effects and alarms.
- **AMOLED:** dark always-on mode with a dim sleeping cat at night (black pixels use almost no power).
- **Sprites:** drawn at 32×32 and shown at integer scale (×8–×10) so the edges stay crisp.

## 6. Connectivity and companion

- NTP time sync and a weather display.
- A web config page hosted on the ESP32: goals, reminders, weight history, task list, CSV export and weekly charts.
- Optional: Google Calendar or Todoist sync, and Home Assistant integration.

## 7. MVP order

1. Clock and idle cat animation (graphics pipeline)
2. Water tracker and stats affecting the cat (core loop)
3. Weight tracker and body stages (core, mandatory)
4. Vitamin reminders and alarm (RTC and speaker)
5. Wi-Fi web config page
6. Tasks (added by voice, completed on the device)
7. Activity tracker
8. Gamification v1: XP, coins, streaks, daily quests, Perfect Day
9. Gamification v2: shop, room, weekly boss, collectibles, focus expeditions
10. Gamification v3: making it visible (daily ceremonies, Home markers, distinct celebrations, then room and
    unlocks, boss on Home, mystery gifts)
11. Social features

### Order for finishing the product

Steps 1 to 8 above are built, step 9 is partly built, and step 10 is built with placeholder art. Everything below is
what is left, in the order to do it. Earlier steps make the later ones safer or cheaper, so the order matters.

1. **Run it on the board for a week.** Use it daily. This produces the real list of bugs and tuning before more is
   built on top: IMU thresholds, dimming and burn-in, memory with Wi-Fi on, drawing speed, volume, RTC drift, and
   the reward balance in `balance.hpp`.
2. **Safety net (built).** Done before changing saved data or the UI any further.
   - A save migration path: `upgrade()` in `save.cpp` converts older saves one version at a time, and the
     saves in `tests/saves/` must keep loading (see "Changing the meaning of a saved value" in `Game.md`).
   - A headless smoke test (`tools/smoke_test.py`, run by `ctest`) that visits every page and overlay, with a
     new game and with a 9-day save, and keeps the screenshots in `build/smoke/`.
   - CI (`.github/workflows/ci.yml`) that builds with warnings as errors, runs the tests and the smoke test,
     and builds the board firmware on every push.
3. **Gamification v3, items 4 to 6 (built):** the daily ceremonies (morning card, evening wrap-up, Sunday report
   card), the streak flame and quest pips on Home, and distinct celebrations. They need no new saved data and fix
   the "I forget the game exists" problem straight away. The flame, the ceremony screens and the celebrations use
   placeholder art and beeps for now (see step 4 and the sprite list in section 8).
4. **Real art.** Start with the 5 body stages and an idle animation (the weight feature depends on them), then the
   pill-bottle, drinking and scale sprites. Draw the room items, boss damage states and gift in step 5 as that work
   starts. Replace the placeholders from `tools/make_placeholders.py` as each real sprite arrives.
5. **Gamification v3, items 1, 2 and 7 (built):** the room on Home with four spots, the Shop page below Home,
   levels that unlock shop items, mystery gifts (found after quests, opened by tapping them) and boss loot. Not
   yet: hats, backgrounds and idle animations as unlocks, and the "best shape" plaque.
6. **Gamification v3, item 3 (built):** the boss in the corner of Home, more battered as its HP drops, with
   "-5" damage numbers flying into it; the knock-out celebration was already there.
7. **Voice tasks.** Choose the speech-to-text backend (most likely a Whisper server over Wi-Fi), then build the
   recording and upload on the board. Until then the board cannot add tasks.
8. **Web config page.** Task editing, naming several vitamins, history charts and CSV export. It builds on the
   Wi-Fi code and benefits from the saved data being settled.
9. **First-run and final polish.**
   - An onboarding flow that sets the weight goal, water goal and vitamin time.
   - Settings for units and timezone, which are fixed to kg, litres and UK time today.
   - A pixel font to replace Montserrat.
   - A real sound set to replace the beeps.
   - A body-stage transformation animation, page transitions and a boot screen.
10. **Later extras:** weather, mini-games, cat dreams, photo album, seasonal events, then social features. The case
    design is also deferred until the hardware is settled.

### Backburner: animation and rendering (ideas, not built)

These ideas are on hold and not part of the order above. Pick them up only after the real art (step 4) exists.

1. **An expressive cat built from parts.** Today each mood is one whole sprite for each body stage. The idea is to
   split the cat into pixel-art parts (body, eyes, pupils, brows, mouth, ears, tail, blush) moved by about 8 to 10
   smooth settings: eye openness, where the pupils look, brow angle, mouth curve, mouth open, ear angle, tail
   swing, blush and squash. Each setting picks a frame for its part and moves it by whole pixels, so the art stays
   crisp. The smoothness shows in the moments between moods: blending, blinking, following your finger.
   - It was first suggested with 20 settings. At 128 px an eye is only 8 to 10 pixels wide, so most settings would
     have just 3 to 5 visible steps. About 10 is enough.
   - It belongs in the UI (for example `src/ui/cat_rig.cpp`): the game decides the mood, and the UI decides how
     the face shows it. Nothing new is saved.
   - Only the parts that move are redrawn, so it is cheaper to animate than swapping whole 256 px sprites.
   - **The art is the bottleneck:** each part needs its own sprite sheet. Start with a placeholder face of 3 or 4
     settings (eye openness, pupil position, mouth curve) to check it looks good and is fast enough on the board.
2. **Fixed 1/30 s animation steps.** Not needed yet: the current animations are LVGL animations, which already run
   at the same speed whatever the frame rate. It becomes useful with item 1, or once there is springy or physical
   movement (squash and bounce, tilting with the IMU, things being thrown). One timer adds up the time passed and
   runs as many 1/30 s steps as fit, at most about 4 per frame so a slow frame doesn't snowball. It is display
   code, so it stays in the UI, apart from the game's once-a-second tick. If 30 fps is the target, `LV_DEF_REFR_PERIOD`
   could also go from 16 to 33 ms, which roughly halves the drawing work and saves power.
3. **Drawing on both cores.** This is already on for the board: `CONFIG_LV_OS_FREERTOS` and
   `CONFIG_LV_DRAW_SW_DRAW_UNIT_CNT=2` in `sdkconfig.defaults` give LVGL a drawing thread on each core of the
   ESP32-S3. LVGL shares out whole drawing jobs (one per widget or layer) rather than splitting one big picture,
   so frames that are mostly one big picture gain little. Before doing more, run the board's `perf` console
   command: if most of each frame is spent waiting for the panel, more cores won't help. If drawing takes most of
   the frame, redraw smaller areas instead, which item 1 does anyway. The simulator draws on one thread, so
   threading bugs only show up on the board.

**Order if picked up:** run `perf` on the board, then build items 1 and 2 together, starting with the placeholder face.

### Backburner: recovering from a bad update (waits for an SD card)

On hold until there is a microSD card for the board. Check that the board revision has a card slot, and which pins
it uses, before starting.

**Built so far:** a save the firmware can't read (for example from newer firmware) is kept in a backup slot in NVS
instead of being saved over, and the `restore` console command (key **B** in the simulator) swaps it back in. That
needs a computer, and it only covers one of the ways an update can go wrong:

- **The new firmware refuses the save.** The backup covers this, but restoring needs the USB console.
- **The new firmware reads the save wrongly** (a bug in an `upgrade()` step). The wrong values are saved over the
  original within 2 seconds, and the backup doesn't help, because the save loaded "successfully".
- **The new firmware crashes or won't start.** The save is safe in NVS, but no screen can be reached to restore it.

The ideas, all doable on the board without a computer once there is a card:

1. **A backup on the first boot of a new firmware version.** Before the new firmware touches the save, copy it to
   the backup slot and to the card. Store a build ID next to the save to notice a new version, or copy whenever the
   save's version is older than `kSaveVersion`. This covers the most likely real failure (the second one above).
2. **Save history on the card.** A dated copy once a day, keeping the last few weeks, plus export and import, so a
   save can be moved to a computer and back. The save in NVS stays the main copy, so the cat still works with the
   card out.
3. **Restore from Settings.** A "Restore backup" row, shown only when a backup exists that this firmware can read,
   with a hold to confirm (like discarding an activity). It offers the NVS backup and the copies on the card, and
   calls `app_restore_backup()` for the NVS one. Restoring is a swap, so it can be undone.
4. **Safe mode.** Count quick reboots in memory that survives a reset (RTC memory). After 3 crashes within a short
   time, start without loading the save and never write it, and show a plain screen: try again, restore a backup
   from the card, or install firmware from the card.
5. **Firmware from the card, with automatic rollback.** Change the single `factory` app partition to two OTA
   partitions and turn on ESP-IDF's app rollback (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`). A new build marks itself
   good only after it has loaded the save and run for a minute; if it crashes first, the bootloader goes back to the
   previous one. With a card, an update can be a `firmware.bin` on it, and the last good firmware can stay on it.
   This is also the groundwork for updates over Wi-Fi.
   - Changing the partition table erases NVS when it is flashed, so export the save to the card first (idea 2).
   - Two app slots need room: they are 8 MB now, so either a 16 MB flash chip or smaller slots.

**Order if picked up:** 1 and 3 first (small, no new saved data, testable in the simulator; 1 can start before the
card arrives), then 2 once the card works, then 4, then 5 together with Wi-Fi updates.

## 8. Sprite list needed

Idle (2–4 frames), sleeping, eating, drinking, sad, sick, celebrating, pill time, the 5 body stages, activity variants (walk, gym, yoga, run), petting or purring, expedition leave and return, and a scale-holding sprite (weigh-in reminder).

For gamification v3: room items (rug, plant, scratching post, window, best-shape plaque), the boss with 3–4 damage states and a knock-out, a streak flame in a few sizes, quest pips, a wrapped gift, the cat presenting a card (morning card and report card), and one celebration animation for each big moment.
