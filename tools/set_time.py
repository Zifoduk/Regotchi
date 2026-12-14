#!/usr/bin/env python3
"""Set the board's clock to this computer's local time over the USB serial console.

Usage: python3 tools/set_time.py [--port /dev/ttyACM0]
Needs pyserial (ESP-IDF's Python has it; tools/esp32.sh uses that one).
"""
import argparse
import glob
import sys
import time
from datetime import datetime

import serial


def find_port():
    ports = sorted(glob.glob("/dev/serial/by-id/*Espressif*")) or sorted(glob.glob("/dev/ttyACM*"))
    return ports[0] if ports else None


def open_port(port, wait_s):
    deadline = time.time() + wait_s
    while True:
        try:
            s = serial.Serial()
            s.port = port
            s.baudrate = 115200
            s.timeout = 0.2
            s.dtr = False  # both lines low: the USB serial port must not reset the chip
            s.rts = False
            s.open()
            return s
        except (serial.SerialException, OSError) as e:
            if time.time() > deadline:
                raise SystemExit(f"Could not open {port}: {e}")
            time.sleep(0.3)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--wait", type=float, default=10, help="seconds to wait for the port to appear")
    args = ap.parse_args()

    port = args.port
    deadline = time.time() + args.wait
    while not port:
        port = find_port()
        if port or time.time() > deadline:
            break
        time.sleep(0.3)
    if not port:
        raise SystemExit("No board found on USB (looked for /dev/ttyACM*).")

    s = open_port(port, args.wait)
    for _ in range(3):
        now = datetime.now()
        s.write(f"\ntime {now:%Y-%m-%d %H:%M:%S}\n".encode())
        s.flush()
        end = time.time() + 2
        while time.time() < end:
            line = s.readline().decode(errors="replace").strip()
            if "Clock set" in line or "running clock set" in line:
                print(f"Board clock set to {now:%Y-%m-%d %H:%M:%S} ({port})")
                return 0
        time.sleep(1)  # still booting: try again
    print("The board did not confirm the time. Is the firmware running? Try again, or type "
          f"'time {datetime.now():%Y-%m-%d %H:%M}' in the monitor.", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
