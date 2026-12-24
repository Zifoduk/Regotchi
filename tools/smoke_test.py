#!/usr/bin/env python3
"""Smoke test: run the simulator headless, visit every page and overlay, and take a screenshot of each.

    python3 tools/smoke_test.py build/tamagotchi_sim build/smoke [build/card/ASSETS.PAK]

ctest runs it (see CMakeLists.txt). It runs the simulator twice with a memory card holding the asset pack: once
with a new game, and once with a save from tests/saves/ that has 9 days of history. A third run has no card, as a
board without one: only the built-in art. It fails if the simulator crashes or exits with an error, if
LVGL logs a warning or an error, if the old save does not load, or if a screenshot is missing or blank.
A run with a wallpaper up checks that Home and the Shop show the catalogue's pictures from the card.
Another run checks that a save the simulator can't read is kept as the backup and can be restored (key B), and
that a version 1 save starts a new founder's game with its settings, kept as the backup.
The last puts a signed update package on the card (tools/make_update.py), first with its signature broken, then
with a damaged firmware, then whole, and taps Update.
Another run goes through a new game's tutorial, a page's hint and the Guide.
Another run pretends to be a release just installed, and checks that What's new shows until it is dismissed.
The screenshots stay in the output folder (one subfolder per run) so you can look at them afterwards.
"""
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OLD_SAVE = ROOT / "tests" / "saves" / "v1_full.txt"  # from before the fresh start (version 2)
SAVE = ROOT / "tests" / "saves" / "v2_full.txt"
TIMEOUT_S = 120

# Each run: a name, the save to start from (None = a new game), the start time, and the script.
# "tour DIR" visits every page and overlay; the rest tries a few real actions on top.
# WAKE lets the screen dim, then touches it: the first wake in a part of the day presents its ceremony.
WAKE = "wait 21000; tap 233 60; wait 800"
SKIP = "screen Home; tap 233 437; wait 500"  # a new game's tutorial opens over Home: skip it
RUNS = [
    ("new_game", None, "2026-12-14 10:30",
     f"wait 500; tour {{dir}}; {SKIP};"
     " key n; key n; screen Tasks; shot {dir}/tasks_with_two.bmp;"
     " screen Home; key a; wait 1200; shot {dir}/alarm_ringing.bmp; key g; wait 1100;"
     f" {WAKE}; shot {{dir}}/morning_card_on_wake.bmp;"
     # 21:00 on Home with the screen on: the wrap-up comes up by itself. Past midnight it is yesterday's recap,
     # and after "Good night" Home shows the recap button.
     " screen Home; advance 660; shot {dir}/wrap_up_at_nine.bmp; advance 210;"
     f" {WAKE}; shot {{dir}}/wrap_up_yesterday.bmp; tap 233 404; wait 500; shot {{dir}}/home_recap_button.bmp; print"),
    ("nine_days", SAVE, "2026-12-20 13:30",
     "wait 500; tour {dir}; screen Home; tap 175 405; wait 500; shot {dir}/home_after_water.bmp;"
     f" advance 480; {WAKE}; shot {{dir}}/report_card_on_wake.bmp; print"),
    # New task: said, a voice server that fails, then typed ("we" and OK), with Retry going back to the words.
    ("new_task", None, "2026-12-14 10:30",
     f"wait 500; {SKIP};"
     " screen New task; shot {dir}/new_task_listen.bmp; say Call mum tomorrow at five.; hold 233 223 600;"
     " wait 200; shot {dir}/new_task_working.bmp; wait 1500; shot {dir}/new_task_heard.bmp;"
     # The clock face opens on 17:00. Tap 18 (inner ring), drag to 23 minutes, OK; then it opens on 18:23, and Cancel.
     " tap 313 257; wait 300; shot {dir}/new_task_hour.bmp; tap 233 303; wait 300; shot {dir}/new_task_minute.bmp;"
     " drag 233 119 308 312 400; shot {dir}/new_task_minute_dragged.bmp; tap 321 394; wait 300;"
     " shot {dir}/new_task_time_set.bmp; tap 313 257; wait 300; shot {dir}/new_task_hour_inner.bmp; tap 145 394;"
     " wait 300; tap 309 329; wait 500;"
     " screen New task; say -; hold 233 223 600; wait 1500; shot {dir}/new_task_failed.bmp; tap 265 394; wait 300;"
     " tap 115 173; tap 150 173; wait 300; shot {dir}/new_task_typing.bmp; tap 415 321; wait 300;"
     " shot {dir}/new_task_typed.bmp; tap 157 329; wait 300; shot {dir}/new_task_retry.bmp; tap 415 321; wait 300;"
     " tap 309 329; wait 500; screen Tasks; shot {dir}/tasks_added.bmp; tour {dir}; print"),
    ("no_card", None, "2026-12-14 10:30", "wait 500; tour {dir}; print"),
]
PACK = None  # the asset pack, if given: every run but "no_card" has a card folder holding it


def is_blank(path):
    """True if the inside of the round screen in a 24-bit BMP is almost all one colour."""
    data = path.read_bytes()
    if len(data) < 54 or data[:2] != b"BM":
        return True
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    row = (width * 3 + 3) & ~3
    colours = set()
    for y in range(height // 4, 3 * height // 4, 4):
        for x in range(width // 4, 3 * width // 4, 4):
            i = offset + y * row + x * 3
            colours.add(data[i:i + 3])
    return len(colours) < 4


def run(name, save, start, script, out_dir):
    folder = out_dir / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    save_path = folder / "save.txt"
    args = [str(SIM), "--headless", "--save", str(save_path), "--start", start,
            "--script", script.format(dir=folder)]
    if PACK and name != "no_card":
        card = folder / "card"
        card.mkdir()
        shutil.copy(PACK, card / "ASSETS.PAK")
        args += ["--card", str(card)]
    if save:
        shutil.copy(save, save_path)  # a copy: the simulator saves over it
    else:
        args.append("--fresh")
    try:
        result = subprocess.run(args, capture_output=True, text=True, timeout=TIMEOUT_S)
    except subprocess.TimeoutExpired:
        return [f"timed out after {TIMEOUT_S} s"]
    output = result.stdout + result.stderr
    (folder / "output.txt").write_text(output)

    problems = []
    if result.returncode != 0:
        problems.append(f"the simulator exited with {result.returncode}")
    problems += [f"LVGL logged: {line.strip()}" for line in output.splitlines()
                 if "[Warn]" in line or "[Error]" in line]
    if save and "started a new game" in output:
        problems.append(f"{save.name} did not load: the simulator started a new game")
    shots = [line.split(" ", 2)[2] for line in output.splitlines() if line.startswith("[sim] screenshot ")]
    toured = [line for line in output.splitlines() if line.startswith("[sim] tour: ")]
    if len(toured) < 2:
        problems.append("the tour visited fewer than 2 screens")
    for shot in shots:
        path = Path(shot)
        if not path.exists():
            problems.append(f"missing screenshot {path.name}")
        elif is_blank(path):
            problems.append(f"blank screenshot {path.name}")
    print(f"{name}: {len(toured)} screens, {len(shots)} screenshots in {folder}")
    return problems


def sim(folder, script, start="2026-12-20 13:30"):
    """Runs the simulator headless on folder/save.txt (its backup is save.txt.backup) and returns its output."""
    args = [str(SIM), "--headless", "--save", str(folder / "save.txt"), "--start", start, "--script", script]
    result = subprocess.run(args, capture_output=True, text=True, timeout=TIMEOUT_S)
    output = result.stdout + result.stderr
    with open(folder / "output.txt", "a") as log:
        log.write(f"$ {script}\n{output}\n")
    if result.returncode != 0:
        output += f"\n(exited with {result.returncode})"
    return output


def game_text(path):
    """A save without its "stored N" line (src/save_store.hpp counts every save there), to compare games."""
    return "".join(line for line in path.read_text().splitlines(keepends=True) if not line.startswith("stored "))


def check_backup(out_dir):
    """A save from newer firmware is kept as the backup, not saved over, and restoring swaps it back in."""
    name = "backup"
    folder = out_dir / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    save, backup = folder / "save.txt", folder / "save.txt.backup"
    old = SAVE.read_text()
    newer = old.replace("version 2\n", "version 99\n", 1)
    problems = []

    # 1. Start with a save this firmware can't read: it becomes the backup and a new game starts.
    save.write_text(newer)
    output = sim(folder, "wait 500; print")
    if "kept it as the backup" not in output or "started a new game" not in output:
        problems.append("an unreadable save did not start a new game with a backup")
    if not backup.exists() or backup.read_text() != newer:
        problems.append("the backup is not an exact copy of the unreadable save")
    if save.read_text() == newer:
        problems.append("the unreadable save was not replaced by the new game")

    # 2. Restoring a backup this firmware still can't read changes nothing.
    new_game = game_text(save)
    output = sim(folder, "wait 500; key b; wait 500")
    if "can't read the backup" not in output or game_text(save) != new_game or backup.read_text() != newer:
        problems.append("restoring an unreadable backup changed something")

    # 3. Once the firmware can read it (here: an old save as the backup), restoring swaps the two.
    backup.write_text(old)
    output = sim(folder, "wait 500; key b; wait 500; print")
    # (Its 9-day streak: its level can grow on loading, from trophies the firmware didn't have when it was saved.)
    if "restored the backup" not in output or "streak 9 (" not in output:
        problems.append("restoring a readable backup did not bring back the 9-day game")
    if "progress 0 1 " not in backup.read_text():
        problems.append("after restoring, the backup is not the new game it replaced")

    # 4. A version 1 save (before the fresh start): a new founder's game with its settings; it is the backup.
    v1 = OLD_SAVE.read_text()
    save.write_text(v1)
    backup.unlink()
    output = sim(folder, "wait 500; print")
    if "a save from before the fresh start" not in output or "lv 1 " not in output:
        problems.append("a version 1 save did not start a new game")
    if not backup.exists() or backup.read_text() != v1:
        problems.append("the version 1 save is not kept as the backup")
    started = save.read_text()
    if "founder 1" not in started or "alarm 1 405 " not in started or "version 2" not in started:
        problems.append("the new game is not a founder's with the old settings")
    output = sim(folder, "wait 500; key b; wait 500")
    if "can't read the backup" not in output:
        problems.append("a version 1 backup could be restored over the new game")

    print(f"{name}: {'ok' if not problems else 'failed'}, the saves are in {folder}")
    return problems


def check_update(out_dir):
    """An update on the card is offered at start-up if it is signed; a damaged one changes nothing, a whole one is
    installed."""
    name = "update"
    folder = out_dir / name
    shutil.rmtree(folder, ignore_errors=True)
    card = folder / "card"
    card.mkdir(parents=True)
    firmware = folder / "firmware.bin"
    firmware.write_bytes(bytes(range(256)) * 300)  # the simulator takes any bytes as a firmware
    shutil.copy(PACK, card / "ASSETS.PAK")
    # Signed with the tests' key, which only the desktop builds trust (src/hal/update_keys.hpp).
    subprocess.run([sys.executable, str(ROOT / "tools/make_update.py"), str(firmware), "--pack", str(PACK),
                    "--out", str(card), "--version", "v2", "--key", str(ROOT / "tests/update_test_key.txt")],
                   check=True, capture_output=True)
    update = card / "UPDATE"
    pack_before = (card / "ASSETS.PAK").stat().st_mtime_ns
    tap_update = "tap 155 322; wait 600"  # the Update button (overlays/update.cpp)
    problems = []

    def go(script):
        args = [str(SIM), "--headless", "--save", str(folder / "save.txt"), "--start", "2026-12-20 13:30",
                "--card", str(card), "--script", script.format(dir=folder)]
        result = subprocess.run(args, capture_output=True, text=True, timeout=TIMEOUT_S)
        output = result.stdout + result.stderr
        with open(folder / "output.txt", "a") as log:
            log.write(f"$ {script}\n{output}\n")
        if result.returncode != 0:
            problems.append(f"the simulator exited with {result.returncode}")
        problems.extend(f"LVGL logged: {line.strip()}" for line in output.splitlines()
                        if "[Warn]" in line or "[Error]" in line)
        return output

    # 0. A manifest changed after it was signed (as someone else's update would be): not offered at all.
    manifest = (update / "MANIFEST.TXT").read_text()
    (update / "MANIFEST.TXT").write_text(manifest.replace("save ", "save 9"))
    output = go("wait 500")
    if "isn't signed with your key" not in output or "is on the card" in output:
        problems.append("an update with a broken signature was offered")
    (update / "MANIFEST.TXT").write_text(manifest)

    # 1. A damaged firmware file: offered, checked, stopped, and nothing on the card changes.
    good = (update / "FIRMWARE.BIN").read_bytes()
    (update / "FIRMWARE.BIN").write_bytes(good[:-1] + b"x")
    output = go(f"wait 500; shot {{dir}}/update_offered.bmp; {tap_update}; shot {{dir}}/update_stopped.bmp")
    if "[update] v2 is on the card" not in output:
        problems.append("the update on the card was not offered")
    if "stopped: the firmware file is damaged" not in output or "restarting" in output:
        problems.append("a damaged firmware was not refused")
    if (card / "ASSETS.OLD").exists() or (card / "ASSETS.PAK").stat().st_mtime_ns != pack_before:
        problems.append("a refused update changed the asset pack")

    # 2. Whole: installed, the old pack kept as ASSETS.OLD, the save copied, and the device restarts.
    (update / "FIRMWARE.BIN").write_bytes(good)
    output = go(f"wait 500; {tap_update}; shot {{dir}}/update_restarting.bmp")
    if "installed v2 over sim" not in output or f"restarting into the new firmware ({len(good)} bytes)" not in output:
        problems.append("a whole update was not installed")
    if not (card / "ASSETS.OLD").exists() or (update / "ASSETS.PAK").exists():
        problems.append("the new asset pack was not put in place, with the old one kept")
    if not (card / "PET" / "SNAP" / "UPDATE.TXT").exists():
        problems.append("the save was not copied before the update")
    if "installed v2" not in (card / "PET" / "UPDATES.TXT").read_text():
        problems.append("the update was not logged in PET/UPDATES.TXT")
    for shot in ("update_offered", "update_stopped", "update_restarting"):
        path = folder / f"{shot}.bmp"
        if not path.exists() or is_blank(path):
            problems.append(f"missing or blank screenshot {shot}.bmp")

    print(f"{name}: {'ok' if not problems else 'failed'}, the card is in {card}")
    return problems


def check_whats_new(out_dir):
    """After an update (from the log older firmware wrote), What's new shows until it is dismissed, then not again."""
    name = "whats_new"
    folder = out_dir / name
    shutil.rmtree(folder, ignore_errors=True)
    pet = folder / "card" / "PET"
    pet.mkdir(parents=True)
    (pet / "UPDATES.TXT").write_text("installed v1.1.0 over v1.0.0\n")
    seen = pet / "SEEN.TXT"
    problems = []

    def go(script, firmware="v1.1.0"):
        args = [str(SIM), "--headless", "--save", str(folder / "save.txt"), "--start", "2026-12-20 13:30",
                "--card", str(folder / "card"), "--firmware", firmware, "--script", script.format(dir=folder)]
        result = subprocess.run(args, capture_output=True, text=True, timeout=TIMEOUT_S)
        output = result.stdout + result.stderr
        with open(folder / "output.txt", "a") as log:
            log.write(f"$ {script}\n{output}\n")
        if result.returncode != 0:
            problems.append(f"the simulator exited with {result.returncode}")
        problems.extend(f"LVGL logged: {line.strip()}" for line in output.splitlines()
                        if "[Warn]" in line or "[Error]" in line)

    def same(one, other):
        return (folder / f"{one}.bmp").read_bytes() == (folder / f"{other}.bmp").read_bytes()

    # Left alone it closes as the device goes Home, comes back on the next wake, and "Got it" dismisses it.
    # (The first wait lets the reminder pop-ups over it go.)
    go(f"wait 12000; shot {{dir}}/start.bmp; wait 62000; {WAKE}; shot {{dir}}/wake.bmp; screen What's new;"
       " wait 300; shot {dir}/opened.bmp")
    if is_blank(folder / "start.bmp") or not same("start", "opened") or not same("wake", "opened"):
        problems.append("What's new did not show at start-up and again on the next wake")
    if seen.exists():
        problems.append("What's new counts as seen without being dismissed")
    go("wait 500; tap 233 384; wait 500; shot {dir}/dismissed.bmp")
    if not seen.exists() or seen.read_text() != "v1.1.0\n" or same("start", "dismissed"):
        problems.append("Got it did not dismiss What's new")
    go("wait 500; shot {dir}/restarted.bmp")
    if same("start", "restarted"):
        problems.append("What's new showed again after it was dismissed")
    go("wait 500", firmware="v1.0.1")
    if seen.read_text() != "v1.0.1\n":
        problems.append("after a roll-back, the next update would not tell of the failed one's changes")

    print(f"{name}: {'ok' if not problems else 'failed'}, screenshots in {folder}")
    return problems


def check_tutorial(out_dir):
    """A new game's tutorial comes back on each wake until it is finished, then not again, and each page's hint shows
    once. A topic of the Guide opens its page."""
    name = "tutorial"
    folder = out_dir / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    problems = []

    def go(script):
        output = sim(folder, script.format(dir=folder))
        problems.extend(line.strip() for line in output.splitlines()
                        if "[Warn]" in line or "[Error]" in line or "(exited with" in line)

    def same(one, other):
        return (folder / f"{one}.bmp").read_bytes() == (folder / f"{other}.bmp").read_bytes()

    def guide_line():
        return next(line for line in (folder / "save.txt").read_text().splitlines() if line.startswith("guide "))

    # Left alone it closes as the device goes Home, and the next wake brings it back.
    go(f"wait 1500; shot {{dir}}/start.bmp; wait 62000; {WAKE}; shot {{dir}}/wake.bmp")
    if is_blank(folder / "start.bmp") or not same("start", "wake") or guide_line() != "guide 0 0":
        problems.append("the tutorial did not show at start-up and again on the next wake")
    # Its six cards: Next is in the middle on the first, then right of Back.
    go("wait 1500; tap 233 394; wait 300; shot {dir}/step_2.bmp;"
       + "".join(f" tap 289 394; wait 300; shot {{dir}}/step_{step}.bmp;" for step in range(3, 7))
       + " tap 289 394; wait 500; shot {dir}/finished.bmp")
    if not guide_line().startswith("guide 1 ") or same("step_6", "finished"):
        problems.append("the tutorial's last card did not finish it")
    go("wait 1500; shot {dir}/restarted.bmp; wait 9000; screen Tasks; wait 2500; shot {dir}/tasks_hint.bmp;"
       " wait 7000; tap 233 20; screen Guide; shot {dir}/guide.bmp; tap 233 291; wait 300; shot {dir}/topic.bmp;"
       " tap 289 398; wait 2500; shot {dir}/show_me.bmp")
    if same("start", "restarted"):
        problems.append("the tutorial showed again after it was finished")
    if not int(guide_line().split()[2]) & (1 << 5):  # pet::Hint::Tasks
        problems.append("the Tasks page's hint did not show")
    if not int(guide_line().split()[2]) & (1 << 4):  # pet::Hint::Activity: the topic tapped was Activity
        problems.append("the Guide's Show me did not open the Activity page")

    print(f"{name}: {'ok' if not problems else 'failed'}, screenshots in {folder}")
    return problems


def check_room(out_dir):
    """The 9-day save with a wallpaper up and a new item placed (saved by key): Home must show them, and the Shop's
    Walls tab must list the wallpapers. A picture that can't be found makes LVGL log a warning, which fails."""
    save = out_dir / "room_save.txt"
    out_dir.mkdir(parents=True, exist_ok=True)
    save.write_text(SAVE.read_text() + "own wall_stars 1\nwallpaper wall_stars\nown cushion 1\nplace 2 cushion\n"
                    "own rug_round 1\nplace 3 rug_round\n")
    script = ("wait 500; screen Home; wait 500; shot {dir}/home_wallpaper.bmp; screen Shop; tap 184 110; wait 500;"
              " shot {dir}/shop_walls.bmp; tap 282 110; wait 500; shot {dir}/shop_pantry.bmp; tap 380 110; wait 500;"
              " shot {dir}/shop_extras.bmp; print")
    problems = [p for p in run("room", save, "2026-12-20 13:30", script, out_dir) if "the tour" not in p]  # no tour
    plain, papered = out_dir / "nine_days" / "home.bmp", out_dir / "room" / "home_wallpaper.bmp"
    if plain.exists() and papered.exists() and plain.read_bytes() == papered.read_bytes():
        problems.append("Home looks the same with a wallpaper up")
    return problems


if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    SIM = Path(sys.argv[1]).resolve()
    PACK = Path(sys.argv[3]).resolve() if len(sys.argv) == 4 else None
    out_dir = Path(sys.argv[2]).resolve()
    failed = False
    for name, save, start, script in RUNS:
        problems = run(name, save, start, script, out_dir)
        for problem in problems:
            print(f"  FAIL {name}: {problem}")
        if problems:
            failed = True
            output = out_dir / name / "output.txt"
            if output.exists():
                print(output.read_text())
    if PACK:  # the wallpapers are on the card only
        problems = check_room(out_dir)
        for problem in problems:
            print(f"  FAIL room: {problem}")
        if problems:
            failed = True
            print((out_dir / "room" / "output.txt").read_text())
    problems = check_backup(out_dir)
    for problem in problems:
        print(f"  FAIL backup: {problem}")
    if problems:
        failed = True
        print((out_dir / "backup" / "output.txt").read_text())
    problems = check_tutorial(out_dir)
    for problem in problems:
        print(f"  FAIL tutorial: {problem}")
    if problems:
        failed = True
        print((out_dir / "tutorial" / "output.txt").read_text())
    problems = check_whats_new(out_dir)
    for problem in problems:
        print(f"  FAIL whats_new: {problem}")
    if problems:
        failed = True
        print((out_dir / "whats_new" / "output.txt").read_text())
    if PACK:
        problems = check_update(out_dir)
        for problem in problems:
            print(f"  FAIL update: {problem}")
        if problems:
            failed = True
            print((out_dir / "update" / "output.txt").read_text())
    sys.exit(1 if failed else 0)
