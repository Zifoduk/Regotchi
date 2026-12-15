#!/usr/bin/env python3
"""Smoke test: run the simulator headless, visit every page and overlay, and take a screenshot of each.

    python3 tools/smoke_test.py build/tamagotchi_sim build/smoke

ctest runs it (see CMakeLists.txt). It runs the simulator twice: once with a new game, and once with a save
from tests/saves/ that has 9 days of history. It fails if the simulator crashes or exits with an error, if
LVGL logs a warning or an error, if the old save does not load, or if a screenshot is missing or blank.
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
RUNS = [
    ("new_game", None, "2026-12-14 10:30",
     "wait 500; tour {dir}; key n; key n; screen Tasks; shot {dir}/tasks_with_two.bmp;"
     " screen Home; key a; wait 1200; shot {dir}/alarm_ringing.bmp; key g; wait 1100; print"),
    ("nine_days", OLD_SAVE, "2026-12-20 13:30",
     "wait 500; tour {dir}; screen Home; tap 64 250; wait 500; shot {dir}/home_after_water.bmp; print"),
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
    sys.exit(1 if failed else 0)
