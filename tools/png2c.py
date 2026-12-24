#!/usr/bin/env python3
"""Convert sprite PNGs into an LVGL C source file.

Sprites in assets/sprites/art/ win over same-named ones in
assets/sprites/placeholder/. Output: sprites.c and sprites.h in --out.

Each sprite is stored as small as its colours allow. Pixel art uses few colours, so most become
indexed images: a palette (the sprite's own list of colours, up to 16 or 256) followed by one
small number per pixel saying which palette colour it is:
  up to 16 colours  -> I4: 4 bits a pixel (a 128x128 cat: 8 KB instead of 64 KB)
  up to 256 colours -> I8: 8 bits a pixel
  more              -> ARGB8888: 32 bits a pixel, the colour itself
Full-screen backgrounds (names starting "view_") are scaled to the screen size and stored as RGB565 instead: LVGL draws it straight
from flash, whereas an indexed image is first decoded into a 32-bit copy in RAM (196 KB for 224x224).
Every sprite has its own palette, so the 16-colour limit is per sprite, not shared.

With --builtin fallback only a small set is built into the firmware (FALLBACK below: icons, the first room items,
bosses and the idle cat of each life stage, about 210 KB); the rest comes from the asset pack on the memory card
(tools/make_pack.py). sprite_known() still knows every name, so the app can tell art that is on the card from a
name that is wrong.

Usage: python3 tools/png2c.py --out build/generated [--builtin all|fallback]
"""
import argparse
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
DIRS = [ROOT / "assets/sprites/placeholder", ROOT / "assets/sprites/art"]  # later wins


def clean_pixels(im):
    channels = iter(im.convert("RGBA").tobytes())  # not getdata() or its successor: no one name works in every Pillow
    for r, g, b, a in zip(channels, channels, channels, channels):
        if a < 128:
            yield (0, 0, 0, 0)
        elif max(r, g, b) < 24:
            yield (0, 0, 0, 255)
        else:
            yield (r, g, b, 255)


# LVGL stores palette colours and ARGB8888 pixels as B, G, R, A.
def bgra(pixel):
    r, g, b, a = pixel
    return bytes((b, g, r, a))


BACKGROUND_PREFIX = "view_"
# Cats are stored at 192 px (scale 2) and 128 px as "<name>_half" (scale 1); LVGL never scales an indexed image.
# 192 px is 1.5x the 128 px art (0.75x the 256 px art), so nearest-neighbour repeats or drops every other art
# pixel: that keeps the palette (and so the I4 format) and the pixels sharp, where smoothing would add hundreds
# of in-between colours.
CAT_SIZE = 192
CAT_HALF_SIZE = 128
DOUBLED_PREFIXES = ("icon_", "boss_", "item_")  # also stored doubled, as "<name>_2x"
BACKGROUND_SIZE = 466  # the screen: backgrounds are scaled to this here, so LVGL draws them 1:1 (no per-frame transform)
BACKGROUND_BRIGHTNESS = 0.4  # 1.0 = as drawn; lower keeps the white text readable on the pastel scenes


# 16 bits a pixel (5 red, 6 green, 5 blue), low byte first. Opaque only: transparency is dropped.
def encode_rgb565(pixels, w):
    data = bytearray()
    for r, g, b, _ in pixels:
        r, g, b = (int(c * BACKGROUND_BRIGHTNESS) for c in (r, g, b))
        value = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        data += bytes((value & 0xFF, value >> 8))
    return bytes(data), "RGB565", w * 2


# The pixel data and LVGL colour format for one sprite, choosing the smallest format that fits.
def encode(pixels, w):
    palette = sorted(set(pixels))
    if len(palette) > 256:
        return b"".join(bgra(p) for p in pixels), "ARGB8888", w * 4
    bits = 4 if len(palette) <= 16 else 8
    slots = 1 << bits  # LVGL expects a full palette: 16 or 256 entries
    index = {colour: i for i, colour in enumerate(palette)}
    data = bytearray(b"".join(bgra(p) for p in palette) + bytes(4 * (slots - len(palette))))
    stride = (w * bits + 7) // 8  # bytes per row
    for y in range(len(pixels) // w):
        row = [index[p] for p in pixels[y * w:(y + 1) * w]]
        if bits == 8:
            data += bytes(row)
        else:  # two pixels per byte, the left one in the high 4 bits
            row += [0] * (stride * 2 - len(row))
            data += bytes((row[i] << 4) | row[i + 1] for i in range(0, len(row), 2))
    return bytes(data), f"I{bits}", stride


# Built into the firmware even with --builtin fallback, so the device still works without a memory card.
FALLBACK = ("icon_", "boss_", "cat_idle_")
# Of the catalogue's pictures only the first version's room items are built in: every entry added since is on the
# card only, so a new catalogue entry never makes the firmware bigger (Economy/Overhaul_plan.md, section 9.4).
FALLBACK_ITEMS = ("rug_round", "plant", "fish_picture", "clock", "scratch_post", "rug_star", "moon_poster",
                  "fish_bowl", "bunting", "golden_fish", "rug_royal", "rainbow_lamp")

# Never built in, not even with --builtin all: the wallpapers and scenes are whole screens (434 KB each), and they
# don't fit the firmware's slot. Only the asset pack on the card has them.
CARD_ONLY = ("view_wall_", "view_scene_")


def built_in(name):
    """True for a sprite the fallback build keeps in the firmware (a doubled one as "<name>_2x" too)."""
    if name.startswith(FALLBACK):
        return True
    base = name[:-3] if name.endswith("_2x") else name
    return base.startswith("item_") and base[len("item_"):] in FALLBACK_ITEMS


def sprite_items():
    """Every sprite, ready to draw: (name, width, height, LVGL colour format, row stride, data), sorted by name.
    Scaled sprites are made here, not by LVGL, which draws them 1:1."""
    sprites = {}
    for d in DIRS:
        for p in sorted(d.glob("*.png")):
            sprites[p.stem] = p
    items = []
    for name, path in sorted(sprites.items()):
        im = Image.open(path).convert("RGBA")
        if name.startswith(BACKGROUND_PREFIX):
            items.append((name, im.resize((BACKGROUND_SIZE, BACKGROUND_SIZE), Image.BILINEAR)))
        elif name.startswith("cat_"):
            items.append((name, im.resize((CAT_SIZE, CAT_SIZE), Image.NEAREST)))
            items.append((name + "_half", im.resize((CAT_HALF_SIZE, CAT_HALF_SIZE), Image.NEAREST)))
        else:
            items.append((name, im))
            if name.startswith(DOUBLED_PREFIXES):
                items.append((name + "_2x", im.resize((im.width * 2, im.height * 2), Image.NEAREST)))
    out = []
    for name, im in sorted(items, key=lambda item: item[0]):
        w, h = im.size
        if name.startswith(BACKGROUND_PREFIX):
            data, cf, stride = encode_rgb565(list(clean_pixels(im)), w)
        else:
            data, cf, stride = encode(list(clean_pixels(im)), w)
        out.append((name, w, h, cf, stride, data))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--builtin", choices=("all", "fallback"), default="all")
    args = ap.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)

    c = ['/* Generated by tools/png2c.py - do not edit. */', '#include "sprites.h"', ""]
    table = []
    formats = {}
    total = 0
    every = sprite_items()
    for name, w, h, cf, stride, data in every:
        if name.startswith(CARD_ONLY) or (args.builtin == "fallback" and not built_in(name)):
            continue
        formats[cf] = formats.get(cf, 0) + 1
        total += len(data)
        c.append(f"static const uint8_t data_{name}[] = {{")
        for i in range(0, len(data), 32):
            c.append("  " + ",".join(str(v) for v in data[i:i + 32]) + ",")
        c.append("};")
        c.append(f"const lv_image_dsc_t spr_{name} = {{")
        c.append(f"  .header = {{ .magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_{cf},"
                 f" .w = {w}, .h = {h}, .stride = {stride} }},")
        c.append(f"  .data_size = {len(data)}, .data = data_{name},")
        c.append("};")
        c.append("")
        table.append(name)

    c.append("const sprite_entry_t g_sprites[] = {")
    c += [f'  {{ "{n}", &spr_{n} }},' for n in table]
    c.append("};")
    c.append(f"const int g_sprite_count = {len(table)};")
    c.append("")
    c.append("static const char * const g_known[] = {")
    c += [f'  "{name}",' for name, *_ in every]
    c.append("};")
    c.append("")
    c.append("int sprite_known(const char * name) {")
    c.append("  for(unsigned i = 0; i < sizeof g_known / sizeof g_known[0]; i++)")
    c.append("    if(strcmp(g_known[i], name) == 0) return 1;")
    c.append("  return 0;")
    c.append("}")
    c.append("")
    c.append("const lv_image_dsc_t * sprite_get(const char * name) {")
    c.append("  for(int i = 0; i < g_sprite_count; i++)")
    c.append("    if(strcmp(g_sprites[i].name, name) == 0) return g_sprites[i].dsc;")
    c.append("  return 0;")
    c.append("}")

    h = ["/* Generated by tools/png2c.py - do not edit. */", "#pragma once",
         '#include "lvgl.h"', "#include <string.h>", "#ifdef __cplusplus", 'extern "C" {', "#endif",
         "typedef struct { const char * name; const lv_image_dsc_t * dsc; } sprite_entry_t;",
         "extern const sprite_entry_t g_sprites[];", "extern const int g_sprite_count;",
         "/* Look up a sprite by file name without extension, e.g. \"cat_idle_s0\". NULL if missing. */",
         "const lv_image_dsc_t * sprite_get(const char * name);",
         "/* 1 if the art has a sprite of this name, built in or in the asset pack on the memory card. */",
         "int sprite_known(const char * name);"]
    h += [f"extern const lv_image_dsc_t spr_{n};" for n in table]
    h += ["#ifdef __cplusplus", "}", "#endif", ""]

    # Only rewrite when content changes, so builds stay incremental.
    for fname, lines in (("sprites.c", c), ("sprites.h", h)):
        p = out / fname
        text = "\n".join(lines) + "\n"
        if not p.exists() or p.read_text() != text:
            p.write_text(text)
    kinds = ", ".join(f"{n} {cf}" for cf, n in sorted(formats.items()))
    print(f"png2c: {len(table)} sprites built in ({kinds}), {total // 1024} KB, of {len(every)}")


if __name__ == "__main__":
    main()
