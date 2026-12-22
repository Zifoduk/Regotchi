#!/usr/bin/env bash
# Build, flash and talk to the firmware on the Waveshare ESP32-S3-Touch-AMOLED-1.75.
#
#   tools/esp32.sh build      build the firmware
#   tools/esp32.sh flash      build, flash and set the board's clock, then exit (add --monitor to keep the serial monitor open)
#   tools/esp32.sh monitor    serial monitor only (Ctrl+] quits; type commands such as `print`)
#   tools/esp32.sh time       set the board's clock to this computer's local time
#   tools/esp32.sh batterylog save the board's battery log to battery_log.csv here and summarise it
#                             (add --clear to wipe it on the board afterwards, --out FILE for another file)
#   tools/esp32.sh erase      wipe the whole flash, including the saved game
#
# Extra arguments go to idf.py, e.g. tools/esp32.sh flash -p /dev/ttyACM1
# ESP-IDF is expected in ~/esp/esp-idf (or set IDF_PATH).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJ="$ROOT/platform/esp32"
IDF="${IDF_PATH:-$HOME/esp/esp-idf}"

if [[ ! -f "$IDF/export.sh" ]]; then
  echo "ESP-IDF not found in $IDF. Install it with:"
  echo "  git clone -b v5.5.5 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf"
  echo "  ~/esp/esp-idf/install.sh esp32s3"
  exit 1
fi
# shellcheck disable=SC1091
source "$IDF/export.sh" >/dev/null

if ! python -c "import PIL" 2>/dev/null; then
  echo "Installing Pillow into ESP-IDF's Python (needed to convert the sprites)..."
  python -m pip install -q pillow
fi

check_port() {
  local p
  for p in /dev/ttyACM*; do
    [[ -e "$p" ]] || { echo "No board found on USB. Plug it in with a data USB-C cable."; exit 1; }
    if [[ ! -r "$p" || ! -w "$p" ]]; then
      echo "No permission to use $p. Run this once, then log out and back in:"
      echo "  sudo usermod -aG dialout \$USER"
      exit 1
    fi
    return
  done
}

cmd="${1:-build}"
shift || true
cd "$PROJ"
case "$cmd" in
  build)   idf.py build "$@" ;;
  flash)   check_port
           monitor=0
           args=()
           for a in "$@"; do [[ "$a" == "--monitor" ]] && monitor=1 || args+=("$a"); done
           idf.py build flash "${args[@]}"
           python "$ROOT/tools/set_time.py" || true
           if [[ $monitor == 1 ]]; then idf.py monitor "${args[@]}"; fi ;;
  monitor) check_port; idf.py monitor "$@" ;;
  time)    check_port; python "$ROOT/tools/set_time.py" ;;
  batterylog) check_port; cd - >/dev/null; python "$ROOT/tools/battery_log.py" "$@" ;; # the CSV goes where you are
  erase)   check_port; idf.py erase-flash "$@" ;;
  *)       sed -n '2,14p' "$0"; exit 1 ;;
esac
