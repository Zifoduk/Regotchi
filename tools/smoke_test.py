#!/usr/bin/env python3
"""Smoke test: run the simulator headless, visit every page and overlay, and take a screenshot of each.

    python3 tools/smoke_test.py build/tamagotchi_sim build/smoke

ctest runs it (see CMakeLists.txt). It runs the simulator twice: once with a new game, and once with a save
from tests/saves/ that has 9 days of history. It fails if the simulator crashes or exits with an error, if
LVGL logs a warning or an error, if the old save does not load, or if a screenshot is missing or blank.
A last run checks that a save the simulator can't read is kept as the backup and can be restored (key B).
The screenshots stay in the output folder (one subfolder per run) so you can look at them afterwards.
"""
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OLD_SAVE = ROOT / "tests" / "saves" / "v1_full.txt"
TIMEOUT_S = 120

# Each run: a name, the save to start from (None = a new game), the start time, and the script.
# "tour DIR" visits every page and overlay; the rest tries a few real actions on top.
# WAKE lets the screen dim, then touches it: the first wake in a part of the day presents its ceremony.
WAKE = "wait 21000; tap 233 60; wait 800"
RUNS = [
    ("new_game", None, "2026-12-14 10:30",
     "wait 500; tour {dir}; key n; key n; screen Tasks; shot {dir}/tasks_with_two.bmp;"
     " screen Home; key a; wait 1200; shot {dir}/alarm_ringing.bmp; key g; wait 1100;"
     f" {WAKE}; shot {{dir}}/morning_card_on_wake.bmp;"
     # 21:00 on Home with the screen on: the wrap-up comes up by itself. Past midnight it is yesterday's recap,
     # and after "Good night" Home shows the recap button.
     " screen Home; advance 660; shot {dir}/wrap_up_at_nine.bmp; advance 210;"
     f" {WAKE}; shot {{dir}}/wrap_up_yesterday.bmp; tap 233 404; wait 500; shot {{dir}}/home_recap_button.bmp; print"),
    ("nine_days", OLD_SAVE, "2026-12-20 13:30",
     "wait 500; tour {dir}; screen Home; tap 175 405; wait 500; shot {dir}/home_after_water.bmp;"
     f" advance 480; {WAKE}; shot {{dir}}/report_card_on_wake.bmp; print"),
]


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


def check_backup(out_dir):
    """A save from newer firmware is kept as the backup, not saved over, and restoring swaps it back in."""
    name = "backup"
    folder = out_dir / name
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    save, backup = folder / "save.txt", folder / "save.txt.backup"
    old = OLD_SAVE.read_text()
    newer = old.replace("version 1\n", "version 99\n", 1)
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
    new_game = save.read_text()
    output = sim(folder, "wait 500; key b; wait 500")
    if "can't read the backup" not in output or save.read_text() != new_game or backup.read_text() != newer:
        problems.append("restoring an unreadable backup changed something")

    # 3. Once the firmware can read it (here: an old save as the backup), restoring swaps the two.
    backup.write_text(old)
    output = sim(folder, "wait 500; key b; wait 500; print")
    if "restored the backup" not in output or "lv 6 " not in output:
        problems.append("restoring a readable backup did not bring back the 9-day game")
    if "progress 0 1 " not in backup.read_text():
        problems.append("after restoring, the backup is not the new game it replaced")

    print(f"{name}: {'ok' if not problems else 'failed'}, the saves are in {folder}")
    return problems


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    SIM = Path(sys.argv[1]).resolve()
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
    problems = check_backup(out_dir)
    for problem in problems:
        print(f"  FAIL backup: {problem}")
    if problems:
        failed = True
        print((out_dir / "backup" / "output.txt").read_text())
    sys.exit(1 if failed else 0)
