#!/usr/bin/env python3
"""Build ASSETS.PAK: every sprite and sound clip in one file, for the memory card.

The sprites and clips are the same as the firmware's (tools/png2c.py and tools/wav2c.py make them the same way), in
LVGL's own formats, so nothing is decoded when one is loaded: its bytes are read into PSRAM and drawn. The reader is
src/hal/asset_pack.hpp; the layout is described there and in Documentation/Storage_and_speed_plan.md, section 3.

Usage: python3 tools/make_pack.py --out build/card/ASSETS.PAK
"""
import argparse
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # png2c and wav2c sit next to this file
import png2c  # noqa: E402
import wav2c  # noqa: E402

MAGIC = b"PETPAK01"
FORMAT = 1
HEADER = struct.Struct("<8sIIII8x")  # magic, format, entry count, CRC-32 of the index, build number
ENTRY = struct.Struct("<40sIIIBBHHHI")  # name, offset, size, CRC-32, kind, pixels, width, height, stride, spare
KIND_SPRITE, KIND_CLIP = 1, 2
PIXELS = {"I4": 1, "I8": 2, "ARGB8888": 3, "RGB565": 4}
ALIGN = 64  # a PSRAM cache line: each asset starts on one


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    assets = []  # (name, kind, pixels, width, height, stride, data)
    for name, w, h, cf, stride, data in png2c.sprite_items():
        assets.append((name, KIND_SPRITE, PIXELS[cf], w, h, stride, data))
    for path, samples in wav2c.clip_items():
        assets.append((path.stem, KIND_CLIP, 0, 0, 0, 0, struct.pack(f"<{len(samples)}h", *samples)))
    assets.sort(key=lambda asset: asset[0].encode())  # the reader looks names up by binary search
    for name, *_ in assets:
        if len(name.encode()) >= 40:
            sys.exit(f"make_pack: the name {name} is too long (39 characters at most)")
    if len({asset[0] for asset in assets}) != len(assets):
        sys.exit("make_pack: two assets have the same name")

    offset = HEADER.size + ENTRY.size * len(assets)
    index = bytearray()
    body = bytearray()
    for name, kind, pixels, w, h, stride, data in assets:
        offset = (offset + ALIGN - 1) // ALIGN * ALIGN
        padding = offset - (HEADER.size + ENTRY.size * len(assets) + len(body))
        body += bytes(padding) + data
        index += ENTRY.pack(name.encode(), offset, len(data), zlib.crc32(data), kind, pixels, w, h, stride, 0)
        offset += len(data)
    build = zlib.crc32(bytes(index))  # changes whenever any asset does: tells packs apart
    pack = HEADER.pack(MAGIC, FORMAT, len(assets), zlib.crc32(bytes(index)), build) + index + body

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_bytes() != pack:  # unchanged: leave the file alone, so builds stay quick
        out.write_bytes(pack)
    sprites = sum(1 for asset in assets if asset[1] == KIND_SPRITE)
    print(f"make_pack: {sprites} sprites, {len(assets) - sprites} clips, {len(pack) // 1024} KB, build {build:08x}")


if __name__ == "__main__":
    main()
