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
#   tools/esp32.sh package    build the firmware and the asset pack and make an update package in build/card/UPDATE
#                             (copy that folder to the memory card; the device offers it at the next start)
#   tools/esp32.sh look SAVE  the look-only build: a firmware that runs the game in SAVE (built in) and never saves
#                             or passes its trial, to time the screens on a device without touching its game; its
#                             update package (with the asset pack) is in build/look/UPDATE. Restart the device to
#                             go back to the firmware before it
#   tools/esp32.sh serve      serve build/card/UPDATE over Wi-Fi (tools/serve_update.py); on the board's console,
#                             `update get <the address it prints>` downloads it onto the card and offers it
#   tools/esp32.sh release VERSION [--dry-run]
#                             build this commit as VERSION (e.g. v1.0.0), sign it here and publish it as a GitHub
#                             release, where devices find it (tools/release.py). Its notes are its part of CHANGELOG.md,
#                             which must be there. --dry-run stops before publishing
#
#   tools/esp32.sh release-build VERSION
#                             only the build half of that: the firmware and the asset pack, not signed (GitHub Actions)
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

# A build folder of its own, so the version given here doesn't stick to the everyday builds
release_build() {
  python "$ROOT/tools/changelog.py" --need "$1" >/dev/null # the device shows it after the update
  idf.py -B build_release -DPROJECT_VER="$1" build
  python "$ROOT/tools/make_pack.py" --out "$ROOT/build/card/ASSETS.PAK"
}

cmd="${1:-build}"
shift || true
CALLER="$PWD"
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
  package) idf.py build "$@"
           python "$ROOT/tools/make_pack.py" --out "$ROOT/build/card/ASSETS.PAK"
           python "$ROOT/tools/make_update.py" "$PROJ/build/tamagotchi.bin" --pack "$ROOT/build/card/ASSETS.PAK" \
             --out "$ROOT/build/card" ;;
  look)    save="$(cd "$CALLER" && realpath "${1:?the save to build in, e.g. tools/look_only/sample_save.txt}")"
           shift
           # A version of its own, look-MMDDhhmm: never a real one, and a new one each build (a look-only firmware fails
           # its trial, and the device won't take a version that failed again)
           idf.py -B build_look -DPET_LOOK_ONLY="$save" -DPROJECT_VER="look-$(date +%m%d%H%M)" build "$@"
           python "$ROOT/tools/make_pack.py" --out "$ROOT/build/card/ASSETS.PAK"
           python "$ROOT/tools/make_update.py" "$PROJ/build_look/tamagotchi.bin" --pack "$ROOT/build/card/ASSETS.PAK" \
             --out "$ROOT/build/look" ;;
  serve)   python "$ROOT/tools/serve_update.py" "$@" ;;
  release-build) release_build "${1:?the version, e.g. v1.0.0}" ;;
  release) python "$ROOT/tools/release.py" check "$@"
           release_build "$1"
           python "$ROOT/tools/make_update.py" "$PROJ/build_release/tamagotchi.bin" \
             --pack "$ROOT/build/card/ASSETS.PAK" --out "$ROOT/build/release"
           python "$ROOT/tools/release.py" publish "$@" ;;
  *)       sed -n '2,/^set -euo/{/^#/p}' "$ROOT/tools/esp32.sh"; exit 1 ;;
esac
