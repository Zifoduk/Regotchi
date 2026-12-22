#!/usr/bin/env python3
"""Save the board's battery log to a CSV file and summarise how fast the battery drains.

The board takes a sample every 5 minutes (and at start-up and when USB power comes or goes) and keeps the
last two days in flash, so you can run it on battery, plug it in afterwards and read what happened.

Usage: python3 tools/battery_log.py [--port /dev/ttyACM0] [--out battery_log.csv] [--clear] [--capacity-mah 2000]
       python3 tools/battery_log.py --summary battery_log.csv   (summarise a saved file; no board needed)
Needs pyserial to talk to the board (ESP-IDF's Python has it; `tools/esp32.sh batterylog` uses that one).

Columns: time (the board's clock), percent (empty with no battery), plugged_in (1 on USB power),
brightness (screen brightness in percent, 0 = off), event (start, plugged in, unplugged),
millivolts (the battery voltage, in 6 mV steps; empty in samples taken before it was logged).

The percent is the power chip's own guess and can be far off until it has learned the battery, so when the log has
voltages the summary also works out the charge from the voltage (a typical LiPo curve) and the current it means.
"""
import argparse
import csv
import io
import sys
import time
from datetime import datetime

MAX_GAP_S = 15 * 60  # two samples further apart than this (the board was off) aren't compared
DEFAULT_CAPACITY_MAH = 2000  # the LP103454 cell in the board

# Charge left (%) at a resting voltage (mV) for a typical LiPo cell at a light load like this board's (about 0.05C).
# A guess for any one cell: measure your own (see Documentation/Code/Platform.md) and put it here for better numbers.
LIPO_CURVE = [
    (3270, 0), (3610, 5), (3690, 10), (3710, 15), (3730, 20), (3750, 25), (3770, 30), (3790, 35), (3800, 40),
    (3820, 45), (3840, 50), (3850, 55), (3870, 60), (3910, 65), (3950, 70), (3980, 75), (4020, 80), (4080, 85),
    (4110, 90), (4150, 95), (4200, 100),
]


def charge_from_voltage(millivolts):
    """The charge left in percent (a float) for a battery voltage, from LIPO_CURVE."""
    if millivolts <= LIPO_CURVE[0][0]:
        return 0.0
    for (v0, p0), (v1, p1) in zip(LIPO_CURVE, LIPO_CURVE[1:]):
        if millivolts <= v1:
            return p0 + (p1 - p0) * (millivolts - v0) / (v1 - v0)
    return 100.0


def group_of(brightness):
    return "screen off" if brightness == 0 else "dimmed (under 10%)" if brightness < 10 else "screen on"


def read_from_board(port, wait_s, clear):
    from set_time import find_port, open_port  # needs pyserial; not needed for --summary

    port = port or find_port()
    if not port:
        raise SystemExit("No board found on USB (looked for /dev/ttyACM*).")
    s = open_port(port, wait_s)
    s.reset_input_buffer()
    s.write(b"\nbatterylog\n")
    s.flush()
    lines, started = [], False
    deadline = time.time() + 10
    while time.time() < deadline:
        line = s.readline().decode(errors="replace").strip()
        if line.startswith("[batlog] begin"):
            started, lines = True, []
        elif line.startswith("[batlog] end"):
            break
        elif started and line:
            lines.append(line)
            deadline = time.time() + 5  # still coming
    else:
        raise SystemExit("The board did not send its battery log. Is the firmware running and up to date?")
    if clear:
        s.write(b"batterylog clear\n")
        s.flush()
    return "\n".join(lines) + "\n"


def summarise(text, capacity_mah=DEFAULT_CAPACITY_MAH):
    rows = list(csv.DictReader(io.StringIO(text)))
    if not rows:
        print("The log is empty.")
        return
    print(f"{len(rows)} samples, {rows[0]['time']} to {rows[-1]['time']}")
    starts = sum(1 for r in rows if r["event"] == "start")
    if starts > 1:
        print(f"{starts} start-ups (restarts, or the battery running flat)")

    # Drain on battery: compare each sample with the next while unplugged, grouped by what the screen was doing.
    # Per group: [gauge % dropped, hours, voltage-based % dropped, hours with a voltage at both ends].
    groups = {name: [0, 0.0, 0.0, 0.0] for name in ("screen off", "dimmed (under 10%)", "screen on")}
    for a, b in zip(rows, rows[1:]):
        if a["plugged_in"] == "1" or b["plugged_in"] == "1" or not a["percent"] or not b["percent"]:
            continue
        if b["event"] == "start":
            continue
        seconds = (datetime.fromisoformat(b["time"]) - datetime.fromisoformat(a["time"])).total_seconds()
        if seconds <= 0 or seconds > MAX_GAP_S:
            continue
        group = groups[group_of(int(a["brightness"]))]
        group[0] += int(a["percent"]) - int(b["percent"])
        group[1] += seconds / 3600
        if a.get("millivolts") and b.get("millivolts"):
            group[2] += charge_from_voltage(int(a["millivolts"])) - charge_from_voltage(int(b["millivolts"]))
            group[3] += seconds / 3600

    total_drop = sum(g[0] for g in groups.values())
    total_hours = sum(g[1] for g in groups.values())
    if total_hours < 0.5:
        print("Not enough time on battery to work out the drain yet (unplug it for an hour or more).")
        return
    print("On battery, by the power chip's percent:")
    for name, (drop, hours, _, _) in groups.items():
        if hours >= 0.25:
            print(f"  {name:20} {drop:4d}% in {hours:5.1f} h  = {drop / hours:5.1f} %/h")
    rate = total_drop / total_hours
    print(f"  {'all':20} {total_drop:4d}% in {total_hours:5.1f} h  = {rate:5.1f} %/h", end="")
    print(f"  -> a full charge lasts about {100 / rate:.0f} h" if rate > 0 else "")

    volt_hours = sum(g[3] for g in groups.values())
    if volt_hours < 0.5:
        print("No battery voltages in this log yet (they are logged from this firmware on).")
        return
    print(f"On battery, by the voltage (a typical LiPo curve, {capacity_mah} mAh):")
    for name, (_, _, drop, hours) in groups.items():
        if hours >= 0.25:
            print(f"  {name:20} {drop:5.1f}% in {hours:5.1f} h  = {drop / hours:5.1f} %/h"
                  f"  = about {capacity_mah * drop / 100 / hours:4.0f} mA")
    volt_drop = sum(g[2] for g in groups.values())
    volt_rate = volt_drop / volt_hours
    print(f"  {'all':20} {volt_drop:5.1f}% in {volt_hours:5.1f} h  = {volt_rate:5.1f} %/h"
          f"  = about {capacity_mah * volt_rate / 100:4.0f} mA", end="")
    print(f"  -> a full charge lasts about {100 / volt_rate:.0f} h" if volt_rate > 0 else "")

    # How far the chip's percent is from the voltage's, to see how well the chip knows the battery.
    on_battery = [r for r in rows if r["plugged_in"] != "1" and r["percent"] and r.get("millivolts")]
    if on_battery:
        print("The power chip's percent against the voltage (on battery):")
        step = max(1, len(on_battery) // 10)
        for r in on_battery[::step]:
            mv = int(r["millivolts"])
            print(f"  {r['time']}  chip {int(r['percent']):3d}%  {mv} mV  voltage says {charge_from_voltage(mv):3.0f}%")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--port")
    ap.add_argument("--wait", type=float, default=10, help="seconds to wait for the port to appear")
    ap.add_argument("--out", default="battery_log.csv", help="the CSV file to write")
    ap.add_argument("--clear", action="store_true", help="wipe the log on the board after saving it")
    ap.add_argument("--summary", metavar="CSV", help="summarise a CSV saved earlier instead of reading the board")
    ap.add_argument("--capacity-mah", type=int, default=DEFAULT_CAPACITY_MAH,
                    help="the battery's capacity, to turn the drain into a current")
    args = ap.parse_args()

    if args.summary:
        with open(args.summary, newline="") as f:
            summarise(f.read(), args.capacity_mah)
        return 0

    text = read_from_board(args.port, args.wait, args.clear)
    with open(args.out, "w", newline="") as f:
        f.write(text)
    print(f"Saved the battery log to {args.out}" + (" and cleared it on the board" if args.clear else ""))
    summarise(text, args.capacity_mah)
    return 0


if __name__ == "__main__":
    sys.exit(main())
