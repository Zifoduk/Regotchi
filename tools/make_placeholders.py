#!/usr/bin/env python3
"""Generate placeholder sprites from the hand-made art.

Reads   assets/sprites/art/*.png          (your real sprites, never modified)
Writes  assets/sprites/placeholder/*.png  (generated stand-ins)

Any sprite that exists in art/ is never generated, so drawing a real
sprite with the same file name automatically replaces its placeholder.

Usage:  python3 tools/make_placeholders.py [--sheet out.png]
"""
import argparse
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ART = ROOT / "assets" / "sprites" / "art"
OUT = ROOT / "assets" / "sprites" / "placeholder"

# Palette (see Documentation/Art/8bit_Pet_Character.md)
PAL = {
    ".": (0, 0, 0, 0),
    "K": (0x00, 0x00, 0x00, 255),  # outline
    "P": (0xFD, 0xDA, 0xE3, 255),  # base pink
    "A": (0xF3, 0x8A, 0xAD, 255),  # accent pink
    "W": (0xFF, 0xFF, 0xFF, 255),  # highlight white
    "S": (0xAD, 0x9B, 0x9E, 255),  # soft grey (eye corners)
    "B": (0x3D, 0x86, 0xFF, 255),  # water / sweat blue
    "L": (0xA8, 0xD4, 0xFF, 255),  # light blue
    "G": (0x73, 0x68, 0x80, 255),  # prop grey
    "D": (0x51, 0x42, 0x5B, 255),  # prop dark grey
    "Y": (0xFF, 0xD9, 0x66, 255),  # reward gold
    "O": (0xE0, 0xA9, 0x3A, 255),  # gold shade
    "R": (0xE8, 0x50, 0x5B, 255),  # alert red
    "V": (0x7B, 0xD8, 0x8F, 255),  # leaf green
    "E": (0x3E, 0x8E, 0x5A, 255),  # leaf shade
    "M": (0xC9, 0x8A, 0x5A, 255),  # wood
    "N": (0x9A, 0x5B, 0x3C, 255),  # wood shade
    "U": (0xB7, 0x9C, 0xFF, 255),  # purple
}
BASE = PAL["P"]
BLACK = PAL["K"]

# thirsty, heavy, unwell and restless are the sad faces for an ignored reminder
# (water, weigh-in, vitamins, activity).
MOODS = ["idle", "happy", "active", "sleep", "sad", "sick", "thirsty", "heavy", "unwell", "restless"]
STAGE_WIDTH = [1.00, 0.93, 0.86, 0.80, 0.74]  # body width per weight stage

# Face geometry of the idle sprite (native 128x128 pixels)
EYE_L = (49, 51)  # centre of left eye
EYE_R = (74, 51)  # centre of right eye
EYE_BOXES = [(48, 50, 52, 54), (72, 49, 76, 53)]  # x0, y0, x1, y1 inclusive
MOUTH_BOX = (59, 49, 68, 56)
FACE_BOX = (44, 46, 80, 60)  # kept unscaled when slimming


def clean(im: Image.Image) -> Image.Image:
    """Snap near-blacks to pure black and drop near-invisible pixels."""
    im = im.convert("RGBA")
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            if a < 128:
                px[x, y] = (0, 0, 0, 0)
            elif max(r, g, b) < 24:
                px[x, y] = BLACK
            else:
                px[x, y] = (r, g, b, 255)
    return im


def fill(im, box, col):
    x0, y0, x1, y1 = box
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            im.putpixel((x, y), col)


def put(im, pts, col=BLACK):
    for p in pts:
        im.putpixel(p, col)


def erase_face(im):
    for b in EYE_BOXES:
        fill(im, b, BASE)
    fill(im, MOUTH_BOX, BASE)


def closed_eye(cx, cy):
    # a small downward curve:  -._.-
    return [(cx - 2, cy), (cx - 1, cy + 1), (cx, cy + 1), (cx + 1, cy + 1), (cx + 2, cy)]


def make_sleep(idle):
    im = idle.copy()
    erase_face(im)
    put(im, closed_eye(*EYE_L) + closed_eye(*EYE_R))
    put(im, [(62, 53), (63, 54), (64, 53), (65, 54), (66, 53)])  # small "w" mouth
    return im


def make_sad(idle):
    im = idle.copy()
    erase_face(im)
    for cx, cy in (EYE_L, EYE_R):
        fill(im, (cx - 1, cy - 1, cx + 1, cy + 1), BLACK)
    # frown (an arch)
    put(im, [(61, 53), (62, 53), (63, 52), (64, 52), (65, 52), (66, 53), (67, 53),
             (60, 54), (61, 54), (67, 54), (68, 54)])
    # tear under the left eye
    put(im, [(48, 54), (48, 55), (47, 56), (48, 56), (49, 56), (47, 57), (48, 57), (49, 57)], PAL["B"])
    put(im, [(47, 56)], PAL["L"])
    return im


def make_sick(idle):
    im = make_sad(idle)
    # paler body: swap the pinks for washed-out versions
    swap = {PAL["P"]: (0xEE, 0xE4, 0xE8, 255), PAL["A"]: (0xC9, 0xB3, 0xBC, 255)}
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            if px[x, y] in swap:
                px[x, y] = swap[px[x, y]]
    return im


def recolour(im, swap):
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            if px[x, y] in swap:
                px[x, y] = swap[px[x, y]]
    return im


def sad_face(idle, tear=True):
    """The sad face: dot eyes and a frown, with or without the tear."""
    im = make_sad(idle)
    if not tear:
        fill(im, (47, 54, 49, 57), BASE)
    return im


def make_thirsty(idle):
    # no tear (no water left!), tongue hanging out under the frown
    im = sad_face(idle, tear=False)
    fill(im, (63, 55, 65, 57), PAL["A"])
    put(im, [(62, 55), (62, 56), (66, 55), (66, 56), (63, 58), (64, 58), (65, 58), (62, 57), (66, 57)])
    return im


def make_heavy(idle):
    # sad and rounder: the body is widened around the unscaled face
    return slim(sad_face(idle), 1.06)


def make_unwell(idle):
    # sad with a greenish, queasy tint
    im = sad_face(idle, tear=False)
    return recolour(im, {PAL["P"]: (0xDD, 0xEB, 0xC8, 255), PAL["A"]: (0xA9, 0xC4, 0x8E, 255)})


def make_restless(idle):
    # droopy half-closed eyes and a flat mouth: bored from sitting still
    im = idle.copy()
    erase_face(im)
    for cx, cy in (EYE_L, EYE_R):
        put(im, [(cx - 2, cy), (cx - 1, cy), (cx, cy), (cx + 1, cy), (cx + 2, cy)])
        put(im, [(cx - 1, cy + 1), (cx, cy + 1), (cx + 1, cy + 1)])
    put(im, [(61, 53), (62, 53), (63, 53), (64, 53), (65, 53), (66, 53), (67, 53)])
    return im


def slim(im, factor):
    """Narrow the body around the canvas centre, keeping the face crisp."""
    if abs(factor - 1.0) < 0.001:
        return im.copy()
    w, h = im.size
    cx = w / 2
    out = Image.new("RGBA", im.size, (0, 0, 0, 0))
    src = im.load()
    dst = out.load()
    for x in range(w):
        sx = int(round(cx + (x + 0.5 - cx) / factor - 0.5))
        if 0 <= sx < w:
            for y in range(h):
                dst[x, y] = src[sx, y]
    face = im.crop(FACE_BOX)
    out.paste(face, (FACE_BOX[0], FACE_BOX[1]))
    return out


def from_grid(rows, scale=2):
    width = max(len(r) for r in rows)
    im = Image.new("RGBA", (width, len(rows)), (0, 0, 0, 0))
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            im.putpixel((x, y), PAL[ch])
    return im.resize((width * scale, len(rows) * scale), Image.NEAREST)


ICONS = {
    "icon_heart": [
        "................",
        "................",
        "...KKKK..KKKK...",
        "..KAWWAKKAAAAK..",
        "..KAWAAAAAAAAK..",
        "..KAAAAAAAAAAK..",
        "..KAAAAAAAAAAK..",
        "...KAAAAAAAAK...",
        "....KAAAAAAK....",
        ".....KAAAAK.....",
        "......KAAK......",
        ".......KK.......",
        "................",
    ],
    "icon_glass": [
        "................",
        "...KKKKKKKKKK...",
        "...KWLLLLLLLK...",
        "...KWLLLLLLLK...",
        "...KBBBBBBBBK...",
        "...KWBBBBBBBK...",
        "....KWBBBBBK....",
        "....KWBBBBBK....",
        "....KBBBBBBK....",
        "....KBBBBBBK....",
        ".....KBBBBK.....",
        ".....KKKKKK.....",
    ],
    "icon_pill": [
        ".....KKKKKK.....",
        ".....KAAAAK.....",
        ".....KAAAAK.....",
        "....KKKKKKKK....",
        "....KWWWWWWK....",
        "....KAAAAAAK....",
        "....KAWWWWAK....",
        "....KAWKKWAK....",
        "....KAWWWWAK....",
        "....KAAAAAAK....",
        "....KWWWWWWK....",
        "....KKKKKKKK....",
    ],
    "icon_zz": [
        "........KKKKKKK.",
        ".............K..",
        "............K...",
        "...........K....",
        "..........K.....",
        ".........KKKKKKK",
        "................",
        "..KKKKK.........",
        ".....K..........",
        "....K...........",
        "...K............",
        "..KKKKK.........",
    ],
    "icon_scale": [
        "................",
        "..KKKKKKKKKKKK..",
        ".KWWWWWWWWWWWWK.",
        ".KWWWKKKKKKWWWK.",
        ".KWWKWWWWWWKWWK.",
        ".KWWKWWWKWWKWWK.",
        ".KWWKWWKWWWKWWK.",
        ".KWWWKKKKKKWWWK.",
        ".KWWWWWWWWWWWWK.",
        ".KGGGGGGGGGGGGK.",
        "..KKKKKKKKKKKK..",
    ],
    "icon_alarm": [
        "..KK........KK..",
        ".KAAK.KKKK.KAAK.",
        ".KAAKKWWWWKKAAK.",
        "..KKWWWWKWWWKK..",
        "...KWWWWKWWWWK..",
        "..KWWWWWKWWWWWK.",
        "..KWWWWWKKKWWWK.",
        "..KWWWWWWWWWWWK.",
        "...KWWWWWWWWWK..",
        "...KKWWWWWWWKK..",
        "..KK.KKKKKKK.KK.",
    ],
    "icon_coin": [
        ".....KKKKKK.....",
        "...KKYYYYYYKK...",
        "..KYYWWYYYYYOK..",
        ".KYYWYYYYYYYYOK.",
        ".KYYYOOOOYYOYOK.",
        ".KYYOOKOOOOOYOK.",
        ".KYYYOOOOYYOYOK.",
        ".KYYYYYYYYYYYOK.",
        "..KOYYYYYYYYOK..",
        "...KKOOOOOOKK...",
        ".....KKKKKK.....",
    ],
    "icon_sparkle": [
        ".......K........",
        "......KAK.......",
        "......KAK.......",
        ".....KAWAK......",
        "..KKKAWWWAKKK...",
        ".KAAAWWWWWAAAK..",
        "..KKKAWWWAKKK...",
        ".....KAWAK......",
        "......KAK.......",
        "......KAK.......",
        ".......K........",
    ],
    "icon_thermo": [
        "......KKK.......",
        ".....KWWWK......",
        ".....KWRWK......",
        ".....KWRWK......",
        ".....KWRWK......",
        ".....KWRWK......",
        "....KWRRRWK.....",
        "....KRRRRRK.....",
        "....KRRRRRK.....",
        ".....KKKKK......",
    ],
    "icon_dumbbell": [
        "................",
        ".KKK........KKK.",
        "KGGGK......KGGGK",
        "KGDGKKKKKKKKGDGK",
        "KGDGDDDDDDDDGDGK",
        "KGDGKKKKKKKKGDGK",
        "KGGGK......KGGGK",
        ".KKK........KKK.",
    ],
    "icon_check": [
        "..............KK",
        ".............KAK",
        "............KAK.",
        "KK.........KAK..",
        "KAK.......KAK...",
        ".KAK.....KAK....",
        "..KAK...KAK.....",
        "...KAK.KAK......",
        "....KAKAK.......",
        ".....KAK........",
        "......K.........",
    ],
    # The streak flame on Home, growing with the streak: small, medium, large (same canvas, flame at the bottom).
    "icon_flame_1": [
        "................",
        "................",
        "................",
        "................",
        "................",
        "................",
        ".......K........",
        "......KRK.......",
        ".....KRRK.......",
        ".....KRORK......",
        "....KRROYRK.....",
        "....KROYYRK.....",
        ".....KRYYK......",
        "......KKK.......",
    ],
    "icon_flame_2": [
        "................",
        "................",
        "................",
        "........K.......",
        ".......KRK......",
        "......KRRK......",
        "......KRORK..K..",
        ".....KRROORKKRK.",
        "....KRROOYORRK..",
        "...KRROYYYYORK..",
        "...KROYYWWYORK..",
        "...KROYWWWYORK..",
        "....KROYWYORK...",
        ".....KKKKKKK....",
    ],
    "icon_flame_3": [
        ".......K........",
        "......KRK.....K.",
        "..K...KRRK...KRK",
        ".KRK.KRORK..KRK.",
        ".KRRKKROORK.KRK.",
        "..KRRRROYORKRRK.",
        "..KRROOYYOORRK..",
        ".KRROOYYYYOORRK.",
        ".KROOYYWWYYOORK.",
        "KRROYYWWWWYYORRK",
        "KROOYWWWWWWYOORK",
        "KROOYWWWWWWYOORK",
        ".KROOYYWWYYOORK.",
        "..KKKKKKKKKKKK..",
    ],
    "boss_blob": [
        "................",
        "......KKKK......",
        "....KKGGGGKK....",
        "...KGGGGGGGGK...",
        "..KGGWKGGWKGGK..",
        "..KGGKKGGKKGGK..",
        ".KGGGGGGGGGGGGK.",
        ".KGGGKKKKKKGGGK.",
        ".KGGKWKWKWKKGGK.",
        ".KGGGGGGGGGGGGK.",
        ".KDGGGGGGGGGGDK.",
        "..KDDGGGGGGDDK..",
        "...KKKKKKKKKK...",
    ],
    # The weekly boss on Home, more battered as its HP drops (boss_blob is the healthy one, above).
    "boss_blob_hurt": [
        "................",
        "......KKKK......",
        "....KKGWWGKK....",
        "...KGGWKWWGGK...",
        "..KGGWKGKGKGGK..",
        "..KGGKKGGKGKGK..",
        ".KGGGGGGGGGGGGK.",
        ".KGGGKKKKKKGGGK.",
        ".KGGKWKWKWKKGGK.",
        ".KGGGGGGGGGGGGK.",
        ".KDGGGGGGGGGGDK.",
        "..KDDGGGGGGDDK..",
        "...KKKKKKKKKK...",
    ],
    "boss_blob_beaten": [
        "................",
        "................",
        "......KKKK......",
        "....KKGWWGKK....",
        "...KGGWKWWGGK...",
        "..KGKGKGGKGKGK..",
        "..KGGKGGGGKGGK..",
        ".KGKGKGGGKGKGGK.",
        ".KGRGGGGGGGGRGK.",
        ".KGGKGKGKGKGGGK.",
        ".KGGGKGKGKGGGGK.",
        ".KDGGGGGGGGGGDK.",
        "..KDDKKKKKKDDK..",
        "...KK......KK...",
    ],
    # A mystery gift waiting on the floor.
    "icon_gift": [
        "....KK....KK....",
        "...KYYK..KYYK...",
        "....KYYKKYYK....",
        ".KKKKKKYYKKKKKK.",
        ".KAAAAAKYKAAAAK.",
        ".KAAAAAKYKAAAAK.",
        ".KKKKKKKKKKKKKK.",
        "..KAAAAKYKAAAK..",
        "..KAWAAKYKAAAK..",
        "..KAAAAKYKAAAK..",
        "..KAAAAKYKAAAK..",
        "..KAAAAKYKAAAK..",
        "..KKKKKKKKKKKK..",
    ],
    # Room items: "item_" + the key in kRoomItems (src/game/features/room.cpp). Rugs are wide and flat.
    "item_plant": [
        "......KK.KK.....",
        ".....KVVKVVK....",
        "..KK.KVEKEVK.KK.",
        ".KVVKKVEEEVKKVVK",
        ".KVEEKVVEVVKEEVK",
        "..KVEEKVEVKEEVK.",
        "...KKVEKEKEVKK..",
        ".....KKVEVKK....",
        "......KKEKK.....",
        "....KKKKKKKKK...",
        "....KMMMMMMMK...",
        "....KNNNNNNNK...",
        ".....KMMMMMK....",
        ".....KMMMMMK....",
        ".....KNNNNNK....",
        "......KKKKK.....",
    ],
    "item_fish_picture": [
        "KKKKKKKKKKKKKKKK",
        "KMMMMMMMMMMMMMMK",
        "KMLLLLLLLLLLLLMK",
        "KMLLLLLLLLLLLLMK",
        "KMLLLKKKLLLKLLMK",
        "KMLLKAAAKLKAKLMK",
        "KMLKAWKAAKAAKLMK",
        "KMLKAAAAAAAAKLMK",
        "KMLLKAAAKLKAKLMK",
        "KMLLLKKKLLLKLLMK",
        "KMLLLLLLLLLLLLMK",
        "KMBBBBBBBBBBBBMK",
        "KMMMMMMMMMMMMMMK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_clock": [
        ".....KKKKKK.....",
        "...KKAAAAAAKK...",
        "..KAWWWKWWWWAK..",
        ".KAWWWWKWWWWWAK.",
        ".KAWWWWKWWWWWAK.",
        "KAWWWWWKWWWWWWAK",
        "KAWWWWWKKKKWWWAK",
        "KAWWWWWWWWWWWWAK",
        "KAWWWWWWWWWWWWAK",
        ".KAWWWWWWWWWWAK.",
        ".KAWWWWWWWWWWAK.",
        "..KAWWWWWWWWAK..",
        "...KKAAAAAAKK...",
        ".....KKKKKK.....",
    ],
    "item_scratch_post": [
        "..KKKKKKKKKKKK..",
        "..KAAAAAAAAAAK..",
        "..KKKKKKKKKKKK..",
        "......KMMK......",
        "......KNMK......",
        "......KMNK......",
        "......KMMK......",
        "......KNMK......",
        "......KMNK......",
        "......KMMK......",
        "......KNMK......",
        "......KMNK......",
        "......KMMK......",
        "..KKKKKKKKKKKK..",
        ".KAAAAAAAAAAAAK.",
        ".KKKKKKKKKKKKKK.",
    ],
    "item_moon_poster": [
        "KKKKKKKKKKKKKKKK",
        "KDDDDDDDDDDDDDDK",
        "KDDDDDDKKKDDDWDK",
        "KDWDDDKYYYKDDDDK",
        "KDDDDKYYYKDDDDDK",
        "KDDDDKYYKDDDDDDK",
        "KDDDDKYYKDDDWDDK",
        "KDDDDKYYYKDDDDDK",
        "KDDWDDKYYYKKDDDK",
        "KDDDDDDKYYYYKDDK",
        "KDDDDDDDKKKKDDDK",
        "KDDDDDWDDDDDDDDK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_fish_bowl": [
        "....KKKKKKKK....",
        "...KLLLLLLLLK...",
        "..KKKKKKKKKKKK..",
        ".KLLLLLLLLLLLLK.",
        "KLLLLLLLLLLLLLLK",
        "KLLLKKKLLLLLLLLK",
        "KLLKYYYKLKLLLLLK",
        "KLKYKYYYKYKLLLLK",
        "KLLKYYYKLKLLLWLK",
        "KBLLKKKLLLLLLLBK",
        "KBBBBBBBBBBBBBBK",
        ".KBBBBBBBBBBBBK.",
        "..KKKKKKKKKKKK..",
        ".KGGGGGGGGGGGGK.",
        ".KKKKKKKKKKKKKK.",
    ],
    "item_bunting": [
        "KK............KK",
        "KAKK........KKVK",
        "KAAAKKKKKKKKKVVK",
        ".KAAKBBBKYYYKVK.",
        "..KAKBBBKYYYKK..",
        "...KKKBKKKYK....",
        "......K...K.....",
    ],
    "item_golden_fish": [
        "KKKKKKKKKKKKKKKK",
        "KDDDDDDDDDDDDDDK",
        "KDDDDKKKKDDDDDDK",
        "KDDDKYYYYKDDKKDK",
        "KDDKYWKYYYKKYKDK",
        "KDKYYYYYYYYYYKDK",
        "KDDKYYYYYYKKYKDK",
        "KDDDKOOOOKDDKKDK",
        "KDDDDKKKKDDDDDDK",
        "KDDDDDDDDDDDDDDK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_rainbow_lamp": [
        "....KKKKKKKK....",
        "...KRRRRRRRRK...",
        "..KYYYYYYYYYYK..",
        ".KVVVVVVVVVVVVK.",
        ".KBBBBBBBBBBBBK.",
        ".KUUUUUUUUUUUUK.",
        "..KKKKKKKKKKKK..",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "....KKKKKKKK....",
        "...KGGGGGGGGK...",
        "...KKKKKKKKKK...",
    ],
}


def rug(fill, edge, motif):
    """A flat oval rug for the floor under the cat, 72 x 10: wide enough to show either side of its feet.
    motif(x, y) gives a pattern colour for a pixel inside the border, or None for the fill colour."""
    w, h = 72, 10

    def inside(x, y):
        nx, ny = (x + 0.5 - w / 2) / (w / 2), (y + 0.5 - h / 2) / (h / 2)
        return 0 <= x < w and 0 <= y < h and nx * nx + ny * ny <= 1

    def near_outside(x, y, dist):
        return any(not inside(x + dx, y + dy) for dx in range(-dist, dist + 1) for dy in range(-dist, dist + 1)
                   if abs(dx) + abs(dy) <= dist)

    rows = []
    for y in range(h):
        row = ""
        for x in range(w):
            if not inside(x, y):
                row += "."
            elif near_outside(x, y, 1):
                row += "K"
            elif near_outside(x, y, 2):
                row += edge
            else:
                row += motif(x, y) or fill
        rows.append(row)
    return rows


# Room items that are rugs (see rug() above); added to ICONS below.
RUGS = {
    "item_rug_round": rug("P", "A", lambda x, y: "A" if x % 12 in (5, 6) else None),
    "item_rug_star": rug("B", "L", lambda x, y: "Y" if (x % 12 == 6 and y in (4, 5)) or
                         (x % 12 in (5, 7) and y in (4, 5) and x % 24 == 6) else None),
    "item_rug_royal": rug("R", "Y", lambda x, y: "Y" if abs(x - 35.5) + 2 * abs(y - 4.5) < 6 else None),
}


def load_art(name):
    """A sprite from art/, at the native 128 px the face positions above are measured in.
    Art saved at 256 px (every pixel doubled) is halved first."""
    p = ART / f"{name}.png"
    if not p.exists():
        return None
    im = Image.open(p)
    if im.size == (256, 256):
        im = im.resize((128, 128), Image.NEAREST)
    return clean(im)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sheet", help="also write a contact sheet PNG here")
    args = ap.parse_args()

    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.png"):
        old.unlink()

    idle = load_art("cat_idle_s0")
    if idle is None:
        sys.exit("assets/sprites/art/cat_idle_s0.png is required")

    base = {
        "idle": idle,
        "happy": load_art("cat_happy_s0") or idle,
        "active": load_art("cat_active_s0") or idle,
        "sleep": load_art("cat_sleep_s0") or make_sleep(idle),
        "sad": load_art("cat_sad_s0") or make_sad(idle),
        "sick": load_art("cat_sick_s0") or make_sick(idle),
        "thirsty": load_art("cat_thirsty_s0") or make_thirsty(idle),
        "heavy": load_art("cat_heavy_s0") or make_heavy(idle),
        "unwell": load_art("cat_unwell_s0") or make_unwell(idle),
        "restless": load_art("cat_restless_s0") or make_restless(idle),
    }

    written = []
    for mood in MOODS:
        for stage, factor in enumerate(STAGE_WIDTH):
            name = f"cat_{mood}_s{stage}"
            if (ART / f"{name}.png").exists():
                continue
            slim(base[mood], factor).save(OUT / f"{name}.png")
            written.append(name)

    ICONS.update(RUGS)
    for name, rows in ICONS.items():
        if (ART / f"{name}.png").exists():
            continue
        from_grid(rows).save(OUT / f"{name}.png")
        written.append(name)

    print(f"wrote {len(written)} placeholder sprites to {OUT.relative_to(ROOT)}")

    if args.sheet:
        cells = []
        for mood in MOODS:
            for stage in range(len(STAGE_WIDTH)):
                n = f"cat_{mood}_s{stage}.png"
                p = ART / n if (ART / n).exists() else OUT / n
                cells.append(Image.open(p))
        icons = [Image.open((ART if (ART / f"{n}.png").exists() else OUT) / f"{n}.png") for n in ICONS]
        cols = len(STAGE_WIDTH)
        sheet = Image.new("RGBA", (cols * 130, (len(MOODS) + 1) * 130), (40, 40, 48, 255))
        for i, c in enumerate(cells):
            sheet.alpha_composite(c, ((i % cols) * 130, (i // cols) * 130))
        for i, c in enumerate(icons):
            big = c.resize((c.width * 2, c.height * 2), Image.NEAREST)
            sheet.alpha_composite(big.crop((0, 0, 64, 64)), ((i % 10) * 65, len(MOODS) * 130 + (i // 10) * 65))
        sheet.save(args.sheet)


if __name__ == "__main__":
    main()
