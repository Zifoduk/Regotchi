#!/usr/bin/env python3
"""Build an update package, signed with your key: copy the folder it makes (UPDATE/) to the card's top folder, or
serve it over Wi-Fi (tools/serve_update.py). The device offers the update, checks every file, saves the game, writes
the new firmware to its spare app slot and restarts into it. A firmware that doesn't run for 10 seconds is rolled back.

The package (read by src/hal/update_package.hpp; see Documentation/Storage_and_speed_plan.md, section 6):
  UPDATE/MANIFEST.TXT   version, firmware SHA-256 and size, asset pack SHA-256 and size, save version, serial, and
                        last the Ed25519 signature of all the lines above it
  UPDATE/FIRMWARE.BIN   the firmware (platform/esp32/build/tamagotchi.bin)
  UPDATE/ASSETS.PAK     the asset pack (optional: without one the card's pack stays as it is)

The device installs only an update signed with a key it trusts (src/hal/update_keys.hpp), and only one with a
higher serial (the time it was made) than the last it installed. The master key stays on this computer, outside the
repository: ~/.config/tamagotchi/update_signing_key.txt. Make it once with --new-key, and keep a copy somewhere safe:
without it, the devices only take a new key by cable. GitHub Actions signs with a key of its own (kReleaseKey).

Usage:
  python3 tools/make_update.py --new-key     make your signing key and put its public half in update_keys.hpp
  python3 tools/make_update.py --new-key kReleaseKey --key FILE     the same for GitHub Actions' key
  python3 tools/make_update.py platform/esp32/build/tamagotchi.bin --pack build/card/ASSETS.PAK --out build/card
  tools/esp32.sh package     (builds the firmware and the pack, then runs this)
"""
import argparse
import hashlib
import re
import shutil
import struct
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
APP_DESC_OFFSET = 32  # image header (24 bytes) + first segment header (8): esp_app_desc_t starts the first segment
APP_DESC_MAGIC = 0xABCD5432
DEFAULT_KEY = Path.home() / ".config/tamagotchi/update_signing_key.txt"
KEYS_HEADER = ROOT / "src/hal/update_keys.hpp"


def ed25519():
    try:
        from cryptography.hazmat.primitives.asymmetric import ed25519 as module
    except ImportError:
        sys.exit("signing needs Python's cryptography package: python3 -m pip install cryptography")
    return module


def load_key(path: Path):
    """The private key in path: 64 hex digits (the 32-byte Ed25519 seed)."""
    if not path.is_file():
        sys.exit(f"no signing key at {path}: make one with --new-key (once), or give --key")
    return ed25519().Ed25519PrivateKey.from_private_bytes(bytes.fromhex(path.read_text().strip()))


def public_bytes(key) -> bytes:
    from cryptography.hazmat.primitives import serialization
    return key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)


def new_key(path: Path, name: str):
    """Makes a signing key and writes its public half into src/hal/update_keys.hpp, as name."""
    if path.exists():
        sys.exit(f"{path} is there already: a new key would stop the devices taking updates signed with the old one")
    import os
    seed = os.urandom(32)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.touch(mode=0o600)
    path.write_text(seed.hex() + "\n")
    public = public_bytes(ed25519().Ed25519PrivateKey.from_private_bytes(seed))
    header = KEYS_HEADER.read_text()
    numbers = ", ".join(f"0x{b:02x}" for b in public)
    header, found = re.subn(rf"{name}\[32\] = \{{[^}}]*\}}", f"{name}[32] = {{{numbers}}}", header)
    if found != 1:
        sys.exit(f"{name} not found in {KEYS_HEADER}")
    KEYS_HEADER.write_text(header)
    print(f"Made {path} (keep a copy somewhere safe) and put its public key in {KEYS_HEADER.relative_to(ROOT)}.")
    print("Firmware built from now on takes updates signed with it.")


def sign(lines, key) -> str:
    """The manifest: the lines, then the signature of all of them as the device reads them."""
    text = "\n".join(lines) + "\n"
    return text + f"signature {key.sign(text.encode()).hex()}\n"


def firmware_version(firmware: bytes) -> str:
    """The version ESP-IDF put in the firmware (esp_app_desc_t.version), which the device reports as its own."""
    if len(firmware) < APP_DESC_OFFSET + 48 or firmware[0] != 0xE9:
        sys.exit("this isn't an ESP32 firmware image")
    (magic,) = struct.unpack_from("<I", firmware, APP_DESC_OFFSET)
    if magic != APP_DESC_MAGIC:
        sys.exit("the firmware has no app description where it should")
    version = firmware[APP_DESC_OFFSET + 16 : APP_DESC_OFFSET + 48].split(b"\0")[0].decode()
    if not version or " " in version:
        sys.exit(f"the firmware's version ({version!r}) can't go in a manifest")
    return version


def save_version() -> int:
    """The save version this source tree writes (kSaveVersion in src/game/save.cpp)."""
    found = re.search(r"kSaveVersion\s*=\s*(\d+)", (ROOT / "src/game/save.cpp").read_text())
    if not found:
        sys.exit("kSaveVersion not found in src/game/save.cpp")
    return int(found.group(1))


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for piece in iter(lambda: f.read(1 << 20), b""):
            digest.update(piece)
    return digest.hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("firmware", type=Path, nargs="?", help="the firmware .bin (platform/esp32/build/tamagotchi.bin)")
    ap.add_argument("--pack", type=Path, help="the asset pack to install with it (build/card/ASSETS.PAK)")
    ap.add_argument("--out", type=Path, help="the folder to put UPDATE/ in")
    ap.add_argument("--version", help="the version to name (default: the one in the firmware)")
    ap.add_argument("--save", type=int, help="the newest save version the firmware reads (default: src/game/save.cpp)")
    ap.add_argument("--key", type=Path, default=DEFAULT_KEY, help=f"the private key to sign with (default {DEFAULT_KEY})")
    ap.add_argument("--new-key", nargs="?", const="kUpdateKey", choices=("kUpdateKey", "kReleaseKey"),
                    help="make a signing key (once), then stop")
    args = ap.parse_args()
    if args.new_key:
        new_key(args.key, args.new_key)
        return
    if not args.firmware or not args.out:
        ap.error("the firmware and --out are needed")
    key = load_key(args.key)

    firmware = args.firmware.read_bytes()
    version = args.version or firmware_version(firmware)
    folder = args.out / "UPDATE"
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)

    shutil.copyfile(args.firmware, folder / "FIRMWARE.BIN")
    lines = [f"version {version}", f"firmware {sha256(folder / 'FIRMWARE.BIN')} {len(firmware)}"]
    if args.pack:
        shutil.copyfile(args.pack, folder / "ASSETS.PAK")
        lines.append(f"assets {sha256(folder / 'ASSETS.PAK')} {args.pack.stat().st_size}")
    lines.append(f"save {args.save or save_version()}")
    lines.append(f"serial {int(time.time())}")  # newer than every update made before
    (folder / "MANIFEST.TXT").write_text(sign(lines, key))  # last: the package is complete once it's there

    print(f"{folder}: version {version}, firmware {len(firmware) / 1e6:.2f} MB"
          + (f", asset pack {args.pack.stat().st_size / 1e6:.2f} MB" if args.pack else ", no asset pack"))
    print(f"Signed with {args.key}.")
    print("Serve it (tools/esp32.sh serve), or copy the UPDATE folder to the memory card's top folder and restart.")


if __name__ == "__main__":
    main()
