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
# (water, weigh-in, vitamins, activity); hungry is the empty pantry's.
MOODS = ["idle", "happy", "active", "sleep", "sad", "sick", "thirsty", "heavy", "unwell", "restless", "hungry"]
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


def make_hungry(idle):
    # big round pleading eyes and an open "o" mouth: waiting by the empty bowl
    im = idle.copy()
    erase_face(im)
    for cx, cy in (EYE_L, EYE_R):
        fill(im, (cx - 2, cy - 2, cx + 1, cy + 1), BLACK)
        put(im, [(cx - 1, cy - 1)], PAL["W"])
    put(im, [(63, 53), (64, 53), (62, 54), (65, 54), (62, 55), (65, 55), (63, 56), (64, 56)])
    fill(im, (63, 54, 64, 55), PAL["A"])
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
    # Room items: "item_" + the key in kRoomItems (src/game/features/catalog.cpp). Rugs are wide and flat.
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

# Catalogue entries added with the economy overhaul (phase 3): "item_" + the key in kCatalog.
ICONS.update({
    "item_cushion": [
        "................",
        "................",
        "................",
        "..KK........KK..",
        ".KAAKKKKKKKKAAK.",
        ".KAPPPPPPPPPPAK.",
        "KAPPPWPPPPPPPPAK",
        "KAPPPPPPPAPPPPAK",
        "KAPPPPPPPPPPPPAK",
        "KAPPPPAPPPPPPPAK",
        ".KAAPPPPPPPPAAK.",
        "..KKAAAAAAAAKK..",
        "....KKKKKKKK....",
    ],
    "item_flower_frame": [
        "KKKKKKKKKKKKKKKK",
        "KMMMMMMMMMMMMMMK",
        "KMWWWWWWWWWWWWMK",
        "KMWWWKKKWWWWWWMK",
        "KMWWKAYAKWWWWWMK",
        "KMWWWKKKWWKKKWMK",
        "KMWWWWEWWKUYUKMK",
        "KMWWWWEWWWKKKWMK",
        "KMWWWVEWWWWEWWMK",
        "KMWWWWEWWWVEWWMK",
        "KMWWWWEWWWWEWWMK",
        "KMMMMMMMMMMMMMMK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_wall_shelf": [
        "................",
        "..KKK....KKK....",
        "..KVK...KAAAK...",
        ".KVEVK..KAWAK...",
        "..KMK...KAAAK.KK",
        "..KMK....KKK.KYK",
        "KKKKKKKKKKKKKKKK",
        "KMMMMMMMMMMMMMMK",
        "KKKKKKKKKKKKKKKK",
        "..KNK......KNK..",
        "...KK......KK...",
    ],
    "item_yarn_basket": [
        "................",
        ".....KKKK.......",
        "....KAAWAK.KKK..",
        "...KAWAAAAKBLBK.",
        "...KAAAWAAKLBLK.",
        "..KKKKKKKKKKKKKK",
        "..KMNMNMNMNMNMNK",
        "..KNMNMNMNMNMNMK",
        "..KMNMNMNMNMNMNK",
        "...KNMNMNMNMNMK.",
        "....KKKKKKKKKK..",
    ],
    "item_cat_tree": [
        "..KKKKKKKK......",
        ".KAAAAAAAAK.....",
        "..KKKKKKKK......",
        "....KMMK........",
        "....KNMK..KKKKKK",
        "....KMNKKKAAAAAK",
        "....KNMMMKKKKKKK",
        "....KMNK...KMK..",
        "....KNMK...KNK..",
        "....KMNK...KMK..",
        "....KNMK...KNK..",
        ".KKKKKKKKKKKKKK.",
        "KAAAAAAAAAAAAAAK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_star_garland": [
        "KK............KK",
        "K.KK........KK.K",
        "...KKK....KKK...",
        "..K..KKKKKK..K..",
        ".KYK..KK.K..KYK.",
        "KYYYK.KYK..KYYYK",
        ".KYK.KYYYK..KYK.",
        "..K...KYK....K..",
        "........K.......",
    ],
    "item_aquarium": [
        "KKKKKKKKKKKKKKKK",
        "KLLLLLLLLLLLLLLK",
        "KLLLLLLLWLLLLLLK",
        "KLLKKLLLLLLLLLLK",
        "KLKAAKLLLLKKLLLK",
        "KLLKKLLLLKYYKLLK",
        "KBBBBBBBBBKKBBBK",
        "KBBVBBBBBBBBBVBK",
        "KBVEBBBBBBBBVEBK",
        "KKKKKKKKKKKKKKKK",
        "KDDDDDDDDDDDDDDK",
        "KGKKKKKKKKKKKKGK",
        "KGK..........KGK",
        "KKK..........KKK",
    ],
    "item_record_player": [
        "..........KK....",
        ".........KGK....",
        "........KGK.....",
        "..KKKKKKKKKKKK..",
        ".KDDDDDDDDDDDDK.",
        ".KDKKKKKKKKKDDK.",
        ".KDKAAAAAAAKDDK.",
        ".KDKAAAKAAAKDGK.",
        ".KDKAAAAAAAKDDK.",
        ".KDKKKKKKKKKDDK.",
        "KKKKKKKKKKKKKKKK",
        "KMMMMMMMMMMMMMMK",
        "KNNNNNNNNNNNNNNK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_mirror": [
        ".....KKKKKK.....",
        "...KKYYYYYYKK...",
        "..KYLLLLLLLLYK..",
        ".KYLWWLLLLLLLYK.",
        ".KYLWLLLLLLLLYK.",
        "KYLLLLLLLLLLLLYK",
        "KYLLLLLLLLLLLLYK",
        "KYLLLLLLLLLLLLYK",
        ".KYLLLLLLLLLLYK.",
        ".KYLLLLLLLLLLYK.",
        "..KYLLLLLLLLYK..",
        "...KKYYYYYYKK...",
        ".....KKKKKK.....",
    ],
    "item_floor_lamp": [
        "....KKKKKKKK....",
        "...KYYYYYYYYK...",
        "..KYWYYYYYYYYK..",
        ".KYYYYYYYYYYYYK.",
        ".KKKKKKKKKKKKKK.",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "......KGGK......",
        "....KKKKKKKK....",
        "...KDDDDDDDDK...",
        "...KKKKKKKKKK...",
    ],
    "item_map_poster": [
        "KKKKKKKKKKKKKKKK",
        "KOYYYYYYYYYYYYOK",
        "KYYYYYYYYYYYYYYK",
        "KYYBBBYYYYYYYYYK",
        "KYBBBBBYYYKYKYYK",
        "KYYBVBYYYYYKYYYK",
        "KYYYVYYYYYKYKYYK",
        "KYYYYKYKYYYYYYYK",
        "KYYYYYYYKYKYYYYK",
        "KYYYYYYYYYYKRKYK",
        "KYYYYYYYYYYYKYYK",
        "KOYYYYYYYYYYYYOK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_trophy_shelf": [
        "..KKKKK.........",
        "..KYYYK...KK.KK.",
        "KKKYYYKKK.KAKAK.",
        "KYKYYYKYK.KAAAK.",
        ".KKYYYKK...KAK..",
        "...KYYK.....K...",
        "....KYK....KYK..",
        "...KKKKK..KKKKK.",
        "KKKKKKKKKKKKKKKK",
        "KMMMMMMMMMMMMMMK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_cactus": [
        "......KKKK......",
        ".....KVVVVK.....",
        ".....KVEVVK.KK..",
        "..KK.KVEVVKKVVK.",
        ".KVVKKVEVVKVEVK.",
        ".KVEVKVEVVKVVK..",
        "..KVVVVEVVVVK...",
        "...KKKVEVVKK....",
        ".....KVEVVK.....",
        "....KKKKKKKK....",
        "....KRRRRRRK....",
        "....KNRRRRNK....",
        ".....KRRRRK.....",
        ".....KKKKKK.....",
    ],
    "item_crown_cushion": [
        "....K..K..K.....",
        "...KYKKYKKYK....",
        "...KYYYYYYYK....",
        "...KYRYYYRYK....",
        "...KKKKKKKKK....",
        "..KKRRRRRRRKK...",
        ".KRRRRWRRRRRRK..",
        "KRRRRRRRRRRRRRK.",
        "KRRRRRRRRRRRRRK.",
        ".KKRRRRRRRRRKK..",
        "...KKKKKKKKK....",
    ],
    "item_neon_fish": [
        "KKKKKKKKKKKKKKKK",
        "KDDDDDDDDDDDDDDK",
        "KDDDDUUUUDDDDDDK",
        "KDDDUAAAAUDDUUDK",
        "KDDUAWUAAAUUAUDK",
        "KDUAAAAAAAAAAUDK",
        "KDDUAAAAAAUUAUDK",
        "KDDDUAAAAUDDUUDK",
        "KDDDDUUUUDDDDDDK",
        "KDDDDDDDDDDDDDDK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_founder_plaque": [
        "KKKKKKKKKKKKKKKK",
        "KNMMMMMMMMMMMMNK",
        "KMKKKKKKKKKKKKMK",
        "KMKYYYYYYYYYYKMK",
        "KMKYOYYKKYYOYKMK",
        "KMKYYYKAAKYYYKMK",
        "KMKYYYKAAKYYYKMK",
        "KMKYOYYKKYYOYKMK",
        "KMKYYYYYYYYYYKMK",
        "KMKKKKKKKKKKKKMK",
        "KNMMMMMMMMMMMMNK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_lantern": [
        ".......KK.......",
        ".......KK.......",
        ".....KKKKKK.....",
        "...KKRRRRRRKK...",
        "..KRRRYRRRRRRK..",
        ".KRRRYRRRRRRRRK.",
        ".KKKKKKKKKKKKKK.",
        ".KRRRRRRRRRRRRK.",
        ".KRRYRRRRRRRRRK.",
        "..KRRRRRRRRRRK..",
        "...KKRRRRRRKK...",
        ".....KKKKKK.....",
        "......KYYK......",
        ".......KK.......",
    ],
})

# The pantry (phase 4): food, treats and boosts, and the bowl by a hungry cat.
ICONS.update({
    "icon_bowl": [
        "................",
        "................",
        "................",
        "................",
        "................",
        "..KK........KK..",
        ".KAAKKKKKKKKAAK.",
        "KAAAAAAAAAAAAAAK",
        "KAWAAAAAAAAAAAAK",
        ".KAAAAAAAAAAAAK.",
        "..KKAAAAAAAAKK..",
        "....KKKKKKKK....",
    ],
    "item_food_kibble": [
        "................",
        "....KKKKKKKK....",
        "...KMMNMMNMMK...",
        "..KNMMKMMKMMNK..",
        "..KMKMMNMMMKMK..",
        ".KKKKKKKKKKKKKK.",
        "KAAAAAAAAAAAAAAK",
        "KAWAAAAAAAAAAAAK",
        ".KAAAAAAAAAAAAK.",
        "..KKAAAAAAAAKK..",
        "....KKKKKKKK....",
    ],
    "item_food_fish": [
        "................",
        "...KKKK....KK...",
        "..KLLLLKK.KLK...",
        ".KLWKLLLLKKLK...",
        ".KLLLLLLLLLLK...",
        "..KLLLLLKKKLK...",
        "...KKKKK..KK....",
        ".KKKKKKKKKKKKKK.",
        "KWWWWWWWWWWWWWWK",
        ".KWWWWWWWWWWWWK.",
        "..KKKKKKKKKKKK..",
    ],
    "item_food_feast": [
        "......KKKK......",
        ".....KYYYYK.....",
        "....KYYWYYYK....",
        "...KYYYYYYYYK...",
        "..KYYYYYYYYYYK..",
        "..KOOOOOOOOOOK..",
        ".KKKKKKKKKKKKKK.",
        "KWWWWWWWWWWWWWWK",
        ".KWWWWWWWWWWWWK.",
        "..KKKKKKKKKKKK..",
    ],
    "item_treat_catnip": [
        "......KK........",
        ".....KVVK..KK...",
        "....KVEVK.KVVK..",
        "...KVVEVKKVEVK..",
        "...KVEEVVVEVK...",
        "....KVVEEVVK....",
        ".....KKVEKK.....",
        ".......KEK......",
        ".......KEK......",
        "........K.......",
    ],
    "item_treat_sardine": [
        "................",
        "...KKKKKKKK.....",
        "..KGLLLLLLGK.KK.",
        ".KGWKLLLLLLGKGK.",
        ".KGLLLLLLLLLGGK.",
        "..KGGGGGGGGK.KK.",
        "...KKKKKKKK.....",
    ],
    "item_treat_yarn": [
        "................",
        ".....KKKKK......",
        "...KKBLBBLKK....",
        "..KBLBBLBBLBK...",
        "..KLBBLBBLBBK...",
        ".KBBLBBLBBLBBK..",
        ".KBLBBLBBLBBLK..",
        "..KBBLBBLBBLK...",
        "..KLBBLBBLBBKKKK",
        "...KKBLBBLKK....",
        ".....KKKKK......",
    ],
    "item_boost_tea": [
        "....K..K........",
        ".....K..K.......",
        "................",
        "..KKKKKKKKKK....",
        "..KWWWWWWWWKKK..",
        "..KWVVVVVVWK.K..",
        "..KWVVVVVVWK.K..",
        "..KWWVVVVWWKKK..",
        "...KWWWWWWK.....",
        "....KKKKKK......",
    ],
    "item_boost_bait": [
        "......KK........",
        ".....KRRK.......",
        "....KRRRRK......",
        "...KRRWRRRK.....",
        "...KRRRRRRK.....",
        "....KRRRRK......",
        ".....KKKK.......",
        "......KGK.......",
        "......KGK.KK....",
        "......KGKKGK....",
        "......KGGGK.....",
        ".......KKK......",
    ],
    "item_boost_charm": [
        "...KK....KK.....",
        "..KVVK..KVVK....",
        ".KVEVVKKVVEVK...",
        ".KVVVEVVEVVVK...",
        "..KVVVVVVVVK....",
        "..KVVVVVVVVK....",
        ".KVVVEVVEVVVK...",
        ".KVEVVKKVVEVK...",
        "..KVVK..KVVK....",
        "...KK....KK.....",
    ],
})

# Things the cat wears (phase 6): "item_<key>", drawn on the cat at its head, face or neck (dress_cat() in
# src/ui/widgets.cpp) and in the shop. Hats sit with their bottom on the head; neck things hang from their top row.
ICONS.update({
    "item_wear_collar": [
        ".KKKKKKKKKKKKKKKK.",
        "KRRRRRRRRRRRRRRRRK",
        "KRRRRRRRRRRRRRRRRK",
        ".KKKKKKKKKKKKKKKK.",
        ".......KYYK.......",
        ".......KOOK.......",
        "........KK........",
    ],
    "item_wear_bow": [
        ".KK......KK.",
        "KAAK....KAAK",
        "KAAAKKKKAAAK",
        "KAAAKAAKAAAK",
        "KAAAKKKKAAAK",
        "KAAK....KAAK",
        ".KK......KK.",
    ],
    "item_wear_bandana": [
        "KKKKKKKKKKKKKKKKKK",
        "KBBBBBWBBBBWBBBBBK",
        ".KBBBBBBBBBBBBBBK.",
        "..KBBWBBBBBBWBBK..",
        "...KBBBBBBBBBBK...",
        "....KBBBWBBBBK....",
        ".....KBBBBBBK.....",
        "......KBBBBK......",
        ".......KBBK.......",
        "........KK........",
    ],
    "item_wear_party_hat": [
        ".....YY.....",
        ".....KK.....",
        "....KUYK....",
        "....KYUK....",
        "...KUUYYK...",
        "...KYYUUK...",
        "..KUUYYUUK..",
        "..KYYUUYYK..",
        ".KUUYYUUYYK.",
        ".KYYUUYYUUK.",
        "KKKKKKKKKKKK",
    ],
    "item_wear_glasses": [
        ".KKKK.....KKKK.",
        "K....KKKKK....K",
        "K.W..K...K.W..K",
        "K....K...K....K",
        ".KKKK.....KKKK.",
    ],
    "item_wear_bell": [
        ".KKKKKKKKKKKKKKKK.",
        "KBBBBBBBBBBBBBBBBK",
        "KBBBBBBBBBBBBBBBBK",
        ".KKKKKKKKKKKKKKKK.",
        ".......KKKK.......",
        "......KYYWYK......",
        "......KYYYYK......",
        "......KOOOOK......",
        ".......KKKK.......",
    ],
    "item_wear_beret": [
        "......KK......",
        ".....KUUK.....",
        "..KKKUUUUKKK..",
        ".KUUUUUUUUUUK.",
        "KUUUUUUUUUUUUK",
        "KUUUUUUUUUUUUK",
        ".KKKKKKKKKKKK.",
    ],
    "item_wear_sunglasses": [
        "KKKKKKKKKKKKKKK",
        "KDWDDK...KDWDDK",
        "KDDDDK...KDDDDK",
        ".KDDK.....KDDK.",
        "..KK.......KK..",
    ],
    "item_wear_cape": [
        "KKKKKKKKKKKKKKKKKKKK",
        "KRRRRRRRKYYKRRRRRRRK",
        "KRRRRRRRKOOKRRRRRRRK",
        "KRRRRRRRRKKRRRRRRRRK",
        ".KRRRRRRRRRRRRRRRRK.",
        "..KRRRRRRRRRRRRRRK..",
        "...KKKKKKKKKKKKKK...",
    ],
    "item_wear_crown": [
        "K....KK....K",
        "KK..KYYK..KK",
        "KYK.KYYK.KYK",
        "KYYKYYYYKYYK",
        "KYRYYYBYYRYK",
        "KYYYYYYYYYYK",
        "KOOOOOOOOOOK",
        "KKKKKKKKKKKK",
    ],
    "item_wear_elder_scarf": [
        ".KKKKKKKKKKKKKKKK.",
        "KVEVEVEVEVEVEVEVEK",
        "KEVEVEVEVEVEVEVEVK",
        ".KKKKKKKKKKKKKKKK.",
        "...KVEK...........",
        "...KEVK...........",
        "...KVEK...........",
        "...KKKK...........",
    ],
    "item_founder_scarf": [
        ".KKKKKKKKKKKKKKKK.",
        "KUYUYUYUYUYUYUYUYK",
        "KYUYUYUYUYUYUYUYUK",
        ".KKKKKKKKKKKKKKKK.",
        "...KUYK...........",
        "...KYUK...........",
        "...KUYK...........",
        "...KKKK...........",
    ],
})

# Fur colours (phase 6): the shop's picture is a cat's head in the coat. The colours match kCoats in
# src/ui/widgets.cpp, which paints the cat itself.
FURS = {
    "fur_ginger": (0xF2, 0xA6, 0x5A),
    "fur_grey": (0xBF, 0xC3, 0xCC),
    "fur_cream": (0xFA, 0xEB, 0xC8),
    "fur_night": (0x6E, 0x6E, 0x96),
    "fur_golden": (0xFF, 0xD2, 0x5A),
}
FUR_HEAD = [
    "..K........K..",
    ".KAK......KAK.",
    ".KPAKKKKKKAPK.",
    "KPPPPPPPPPPPPK",
    "KPPKPPPPPPKPPK",
    "KPPKPPPPPPKPPK",
    "KAPPPPKKPPPPAK",
    ".KPPPPPPPPPPK.",
    "..KKKKKKKKKK..",
]


def fur_swatch(rgb):
    """The cat's head with its pinks swapped for the coat, shaded the way widgets.cpp does it."""
    im = from_grid(FUR_HEAD)
    main = (PAL["P"][0] * 3 + PAL["P"][1] * 6 + PAL["P"][2]) // 10
    swap = {}
    for letter in "PA":
        c = PAL[letter]
        bright = (c[0] * 3 + c[1] * 6 + c[2]) // 10
        swap[c] = tuple(min(255, v * bright // main) for v in rgb) + (255,)
    return recolour(im, swap)


# Upgrades (phase 6): a better version of a room item, in the same spot.
ICONS.update({
    "item_plant_leafy": [
        "...KK..KK..KK...",
        "..KVVKKVVKKVVK..",
        ".KVEVKVEEVKVEVK.",
        "KVVEEVVEEVVEEVVK",
        "KVEEVVEVVEVVEEVK",
        ".KVEEKVEEVKEEVK.",
        "..KKVEKVVKEVKK..",
        "....KKVEEVKK....",
        "......KEEK......",
        "....KKKKKKKKK...",
        "....KMMMMMMMK...",
        "....KNNNNNNNK...",
        ".....KMMMMMK....",
        ".....KMMMMMK....",
        ".....KNNNNNK....",
        "......KKKKK.....",
    ],
    "item_plant_flowering": [
        "..KK...KK...KK..",
        ".KAAK.KYYK.KAAK.",
        ".KAYAKKYYKKAYAK.",
        "..KAKVKKKKVKAK..",
        "KVVKVVEVVEVVKVVK",
        "KVEEVVEVVEVVEEVK",
        ".KVEEKVEEVKEEVK.",
        "..KKVEKVVKEVKK..",
        "....KKVEEVKK....",
        "....KKKKKKKKK...",
        "....KUUUUUUUK...",
        "....KUWUUUWUK...",
        ".....KUUUUUK....",
        ".....KUUUUUK....",
        ".....KUUUUUK....",
        "......KKKKK.....",
    ],
    "item_clock_cuckoo": [
        ".......KK.......",
        ".....KKNNKK.....",
        "...KKNNNNNNKK...",
        ".KKNNNNNNNNNNKK.",
        "KNNNNNKKKKNNNNNK",
        ".KMMMKYYYYKMMMK.",
        ".KMMMKYKYYKMMMK.",
        ".KMMMKKKKKKMMMK.",
        ".KMMKWWKWWWKMMK.",
        ".KMMKWWKWWWKMMK.",
        ".KMMKWWKKKWKMMK.",
        ".KMMKWWWWWWKMMK.",
        ".KMMMKKKKKKMMMK.",
        ".KKKKKKKKKKKKKK.",
        "......K..K......",
        "......Y..Y......",
    ],
    "item_scratch_tower": [
        ".KKKKKKKKKKKKKK.",
        ".KAAAAAAAAAAAAK.",
        ".KKKKKKKKKKKKKK.",
        "...KMMK..KMMK...",
        "...KNMK..KNMK...",
        "...KMNKKKKMNK...",
        "...KMKAAAAKMK...",
        "...KNKKKKKKNK...",
        "...KMNK..KMNK...",
        "...KMMK..KMMK...",
        "...KNMK..KNMK...",
        "...KMNK..KMNK...",
        "...KMMK..KMMK...",
        "KKKKKKKKKKKKKKKK",
        "KAAAAAAAAAAAAAAK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_fish_bowl_castle": [
        "....KKKKKKKK....",
        "...KLLLLLLLLK...",
        "..KKKKKKKKKKKK..",
        ".KLLLLLLLLLLLLK.",
        "KLLLLLLLLLLLLLLK",
        "KLLKKKLLLLK.KLLK",
        "KLKYYYKLLKGKGKLK",
        "KKYKYYYKLKGGGKLK",
        "KLKYYYKLLKGKGKLK",
        "KBLKKKLLKGGGGGKK",
        "KBBBBBBBKGGKGGKK",
        ".KBBBBBBKGGKGGK.",
        "..KKKKKKKKKKKK..",
        ".KGGGGGGGGGGGGK.",
        ".KKKKKKKKKKKKKK.",
    ],
})

# Expedition routes (phase 6): a little map of each, for the shop.
def route_map(colour, mark):
    """A folded paper map with a dashed trail and a mark at its end, 16 x 14."""
    rows = [
        "KKKKKKKKKKKKKKKK",
        "KWWWWKWWWWWKWWWK",
        "KWccWKWWWWWKWWWK",
        "KWWcWKcWWWWKWWWK",
        "KWWWcKWcWWWKWWWK",
        "KWWWWKWWcWWKWWWK",
        "KWWWWKWWWcWKWWWK",
        "KWWWWKWWWWcKcWWK",
        "KWWWWKWWWWWKWcWK",
        "KWWWWKWWWWWKWWmK",
        "KWWWWKWWWWWKWmmK",
        "KWWWWKWWWWWKWWWK",
        "KKKKKKKKKKKKKKKK",
    ]
    return [r.replace("c", colour).replace("m", mark) for r in rows]


ICONS.update({
    "item_route_beach": route_map("B", "Y"),
    "item_route_tower": route_map("D", "R"),
    "item_route_party": route_map("U", "A"),
    "item_route_sky": route_map("L", "Y"),
    # Trait items (phase 6): worn by a cat with that personality.
    "item_wear_sweatband": [
        ".KKKKKKKKKKKK.",
        "KRRRRRRRRRRRRK",
        "KRWWRRRRRRWWRK",
        "KRRRRRRRRRRRRK",
        ".KKKKKKKKKKKK.",
    ],
    "item_wear_bow_tie": [
        ".KK......KK.",
        "KBBKK..KKBBK",
        "KBBBBKKBBBBK",
        "KBBWBKKBWBBK",
        "KBBBBKKBBBBK",
        "KBBKK..KKBBK",
        ".KK......KK.",
    ],
    "item_wear_reading_glasses": [
        "...............",
        "KKKKKK...KKKKKK",
        "KL..LKKKKKL..LK",
        "KLLLLK...KLLLLK",
        "KKKKKK...KKKKKK",
    ],
    "item_wear_goggles": [
        "KKKKKKKKKKKKKKKKK",
        "KBKKKKBBBBBKKKKBK",
        "KKLLWLKBBBKLLWLKK",
        ".KLLLLK...KLLLLK.",
        "..KKKK.....KKKK..",
    ],
})


# Season items (phase 7): the season tracks' things, at tiers 10, 20 and 30. Their rugs are with the other rugs.
ICONS.update({
    "item_snow_globe": [
        "....KKKKKK....",
        "..KKLLWLLLKK..",
        ".KLLWLLLLWLLK.",
        ".KLLLLVVLLLLK.",
        "KLWLLVVVVLLWLK",
        "KLLLVVVVVVLLLK",
        ".KWWWWNNWWWWK.",
        "..KKKKKKKKKK..",
        ".KMMMMMMMMMMK.",
        ".KNNNNNNNNNNK.",
        "..KKKKKKKKKK..",
    ],
    "item_snowflake_garland": [
        "KKKKKKKKKKKKKKKKKKKK",
        "..K.....K.....K.....",
        ".WKW...WKW...WKW....",
        "KWWWK.KWWWK.KWWWK...",
        ".WKW...WKW...WKW....",
        "..K.....K.....K.....",
    ],
    "item_wear_woolly_hat": [
        ".....KK.....",
        "....KWWK....",
        "....KKKK....",
        "...KRRRRK...",
        "..KRRWRRRK..",
        ".KRRRRRWRRK.",
        "KWWWWWWWWWWK",
        "KKKKKKKKKKKK",
    ],
    "item_blossom_branch": [
        "...........KAK..",
        "..KAK.....KAPAK.",
        ".KAPAK.NNNNKAK..",
        "..KAKNNN........",
        "....NN...KAK....",
        "NNNNN...KAPAK...",
        ".........KAK....",
    ],
    "item_tulip_pot": [
        ".KRK..KAK..KYK.",
        "KRRRK.KAAK.KYYK",
        "KRRRKKAAAKKYYYK",
        ".KKK.KKKK..KKK.",
        "..KE...E....EK.",
        "...KE..E...EK..",
        "..KKKKKKKKKKK..",
        "..KMMMMMMMMMK..",
        "...KNNNNNNNK...",
        "....KKKKKKK....",
    ],
    "item_wear_flower_crown": [
        ".KAK..KYK..KAK.",
        "KAYAKKYRYKKAYAK",
        ".KAKEEKYKEEKAK.",
        "KEEEEEEEEEEEEEK",
        "KKKKKKKKKKKKKKK",
    ],
    "item_beach_ball": [
        "...KKKKKK...",
        ".KKRRWWBBKK.",
        "KRRRRWWBBBBK",
        "KRRRWWWWBBBK",
        "KYYYWWWWLLLK",
        "KYYYYWWLLLLK",
        ".KKYYWWLLKK.",
        "...KKKKKK...",
    ],
    "item_sun_poster": [
        "KKKKKKKKKKKKKK",
        "KLLLLLLLLLLLLK",
        "KLLLY.Y.YLLLLK",
        "KLLLLYYYLLLLLK",
        "KLLYYYYYYYLLLK",
        "KLLLLYYYLLLLLK",
        "KLLLY.Y.YLLLLK",
        "KBBBBBBBBBBBBK",
        "KKKKKKKKKKKKKK",
    ],
    "item_wear_sun_hat": [
        "......KKKKKK......",
        ".....KYYYYYYK.....",
        ".....KRRRRRRK.....",
        "KKKKKYYYYYYYYKKKKK",
        "KYYYYYYYYYYYYYYYYK",
        ".KKKKKKKKKKKKKKKK.",
    ],
    "item_shell_frame": [
        "KKKKKKKKKKKKKK",
        "KPKPPKPPKPPKPK",
        "KKLLLLLLLLLLKK",
        "KPLBBBBBBBBLPK",
        "KKLBLLYLLLBLKK",
        "KPLBBBBBBBBLPK",
        "KKLLLLLLLLLLKK",
        "KPKPPKPPKPPKPK",
        "KKKKKKKKKKKKKK",
    ],
    "item_sandcastle": [
        "...R...........",
        "...KK.....KK...",
        "..KYYK...KYYK..",
        "..KOYK...KOYK..",
        "..KYYKKKKKYYK..",
        "..KYYOYYOYYYK..",
        ".KYYYYYKKYYYYK.",
        ".KYOYYK..KYYOK.",
        "KKKKKKKKKKKKKKK",
    ],
    "item_wear_sailor_collar": [
        "KKKKKKKKKKKKKKKK",
        "KBWBBBKKKKBBBWBK",
        ".KBWBBBKKBBBWBK.",
        "..KBBBBRRBBBBK..",
        "...KKKKRRKKKK...",
        ".......KK.......",
    ],
    "item_pumpkin": [
        "......KEK.....",
        ".....KEEK.....",
        "..KKKKKKKKKK..",
        ".KOYOYYOYYOYK.",
        "KOYYOYYOYYOYOK",
        "KOYYOYYOYYOYOK",
        "KOYYOYYOYYOYOK",
        ".KOYOYYOYYOOK.",
        "..KKKKKKKKKK..",
    ],
    "item_leaf_garland": [
        "KKKKKKKKKKKKKKKKKKKK",
        "..K......K......K...",
        ".KOK....KRK....KYK..",
        "KOYOK..KRRRK..KYOYK.",
        ".KOK....KRK....KYK..",
        "..K......K......K...",
    ],
    "item_wear_autumn_scarf": [
        ".KKKKKKKKKKKKKKKK.",
        "KROROROROROROROROK",
        "KORORORORORORORORK",
        ".KKKKKKKKKKKKKKKK.",
        "...KROK...........",
        "...KORK...........",
        "...KKKK...........",
    ],
    "item_star_lantern": [
        "......KK......",
        "......KK......",
        "....KKKKKK....",
        "...KYYYYYYK...",
        "..KYYYWWYYYK..",
        "KKKYYWWWWYYKKK",
        "..KYYYWWYYYK..",
        "...KYYKKYYK...",
        "...KYK..KYK...",
        "...KK....KK...",
    ],
    "item_gift_pile": [
        "....KAK........",
        "...KKKKK.......",
        "...KRYRK..KYK..",
        "...KRYRK.KKKKK.",
        "KKKKKKKKKKBYBK.",
        "KUUYUUKVVYVVBK.",
        "KUUYUUKVVYVVBK.",
        "KKKKKKKKKKKKKK.",
    ],
    "item_wear_antlers": [
        "KNK.KNK...KNK.KNK",
        ".KNKNK.....KNKNK.",
        "..KNNK.....KNNK..",
        "...KNK.....KNK...",
        "....KKKRRRKK.....",
        "......KRRRK......",
    ],
})

# Scenes (phase 6): a whole other room for Home. Until there is art they are the room of art/view_home.png with
# its own wall pattern and a tint over everything; "item_<key>" is the shop's swatch. pattern(x, y) gives a palette
# letter, tint is the colour mixed in (as in the wallpapers, only the plain wall gets the pattern).
SCENES = {
    "scene_garden": (lambda x, y: "W" if ((x // 6) * 5 + (y // 5) * 3) % 17 == 0 else "L", (0x7B, 0xD8, 0x8F)),
    "scene_bedroom": (lambda x, y: "U" if (x + y) % 10 < 2 else "P", (0xB7, 0x9C, 0xFF)),
    "scene_attic": (lambda x, y: "N" if y % 9 == 0 or (x + 5 * (y // 9)) % 17 == 0 else "M", (0xC9, 0x8A, 0x5A)),
    "scene_castle": (lambda x, y: "D" if y % 8 == 0 or (x + 6 * ((y // 8) % 2)) % 12 == 0 else "G", (0x73, 0x68, 0x80)),
}
SCENE_TINT = 0.35  # how much of the tint colour is mixed into the room


def tinted(im, rgb):
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            px[x, y] = (int(r + (rgb[0] - r) * SCENE_TINT), int(g + (rgb[1] - g) * SCENE_TINT),
                        int(b + (rgb[2] - b) * SCENE_TINT), a)
    return im


def scene_swatch(pattern, rgb):
    """The scene's wall over a floor of its tint, 16 x 16 with an outline."""
    im = from_grid(wallpaper_swatch(pattern))
    px = im.load()
    for y in range(im.height * 2 // 3, im.height - 2):
        for x in range(2, im.width - 2):
            px[x, y] = rgb + (255,)
    return im


# Wallpapers: "item_<key>" is a swatch for the shop, "view_<key>" Home's background (the room from art/view_home.png
# with its plain wall replaced by the pattern). pattern(x, y) gives a palette letter.
WALLPAPERS = {
    "wall_stripes": lambda x, y: "A" if x % 8 < 3 else "P",
    "wall_dots": lambda x, y: "U" if x % 8 == 3 and y % 8 == 3 or (x + 4) % 8 == 3 and (y + 4) % 8 == 3 else "W",
    "wall_wood": lambda x, y: "N" if x % 12 == 0 or (y + 7 * (x // 12)) % 23 == 0 else "M",
    "wall_stars": lambda x, y: "Y" if (x * 7 + y * 13) % 53 == 0 else "B",
    "wall_tiles": lambda x, y: "G" if x % 10 == 0 or y % 10 == 0 else "L",
    "wall_night": lambda x, y: "W" if (x * 11 + y * 17) % 71 == 0 else ("U" if (x * 5 + y * 3) % 97 == 0 else "D"),
}
WALL_COLOUR = (214, 241, 253, 255)  # the plain wall in art/view_home.png


def wallpaper_swatch(pattern):
    """A 16 x 16 square of the wallpaper with an outline, for the shop."""
    rows = []
    for y in range(16):
        rows.append("".join("K" if x in (0, 15) or y in (0, 15) else pattern(x * 3, y * 3) for x in range(16)))
    return rows


def wallpaper_view(pattern):
    """Home's background with the wallpaper up, or None without the room's art."""
    p = ART / "view_home.png"
    if not p.exists():
        return None
    im = Image.open(p).convert("RGBA")
    # Only the wall itself: the plain colour joined to the top corners (the floor and window share the colour).
    todo = [(0, 0), (im.width - 1, 0), (20, 30), (im.width - 20, 30)]
    seen = set()
    while todo:
        x, y = todo.pop()
        if (x, y) in seen or not (0 <= x < im.width and 0 <= y < im.height) or im.getpixel((x, y)) != WALL_COLOUR:
            continue
        seen.add((x, y))
        todo += [(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)]
    for x, y in seen:
        im.putpixel((x, y), PAL[pattern(x, y)])
    return im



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
    "item_rug_stripes": rug("L", "B", lambda x, y: "W" if x % 8 in (3, 4) else None),
    "item_rug_moon": rug("D", "U", lambda x, y: "Y" if (x % 18 in (8, 9) and y in (3, 4, 5, 6)) or
                         (x % 18 == 10 and y in (3, 6)) else None),
    "item_rug_cloud": rug("W", "L", lambda x, y: "L" if (x % 14 - 7) ** 2 + 4 * (y - 5) ** 2 in (9, 10, 13) else None),
    "item_rug_round": rug("P", "A", lambda x, y: "A" if x % 12 in (5, 6) else None),
    "item_rug_star": rug("B", "L", lambda x, y: "Y" if (x % 12 == 6 and y in (4, 5)) or
                         (x % 12 in (5, 7) and y in (4, 5) and x % 24 == 6) else None),
    "item_rug_royal": rug("R", "Y", lambda x, y: "Y" if abs(x - 35.5) + 2 * abs(y - 4.5) < 6 else None),
    # Seasonal stock (phase 7): each season's rug, sold only in its season.
    "item_rug_snow": rug("W", "L", lambda x, y: "L" if (x * 7 + y * 5) % 11 == 0 else None),
    "item_rug_blossom": rug("P", "A", lambda x, y: "A" if x % 10 in (4, 5) and y in (4, 5) else None),
    "item_rug_sun": rug("Y", "O", lambda x, y: "O" if abs(x - 35.5) + 3 * abs(y - 4.5) < 9 else None),
    "item_rug_sea": rug("B", "L", lambda x, y: "L" if (x + 2 * (y % 3)) % 9 == 0 else None),
    "item_rug_harvest": rug("M", "N", lambda x, y: "O" if x % 9 == 4 else None),
    # The elder's portrait: the cat's face in a gold frame, with a little name plate
    "item_elder_portrait": [
        "KKKKKKKKKKKKKKKK",
        "KYYYYYYYYYYYYYYK",
        "KYKKKKKKKKKKKKYK",
        "KYKUUUUUUUUUUKYK",
        "KYKUKKUUUUKKUKYK",
        "KYKKPPKUUKPPKKYK",
        "KYKKPPPKKPPPKKYK",
        "KYKKPPPPPPPPKKYK",
        "KYKKPKPPPPKPKKYK",
        "KYKKPPPAAPPPKKYK",
        "KYKKAPPPPPPAKKYK",
        "KYKUKPPPPPPKUKYK",
        "KYKUUKKKKKKUUKYK",
        "KYKUUUUUUUUUUKYK",
        "KYKKKKKKKKKKKKYK",
        "KYYYYOOOOOOYYYYK",
        "KKKKKKKKKKKKKKKK",
    ],
    "item_rug_starlight": rug("D", "U", lambda x, y: "Y" if (x * 5 + y * 11) % 17 == 0 else None),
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
        "hungry": load_art("cat_hungry_s0") or make_hungry(idle),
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
    for key, pattern in WALLPAPERS.items():
        ICONS["item_" + key] = wallpaper_swatch(pattern)
        if not (ART / f"view_{key}.png").exists():
            view = wallpaper_view(pattern)
            if view is not None:
                view.save(OUT / f"view_{key}.png")
                written.append(f"view_{key}")
    for name, rows in ICONS.items():
        if (ART / f"{name}.png").exists():
            continue
        from_grid(rows).save(OUT / f"{name}.png")
        written.append(name)
    for key, (pattern, rgb) in SCENES.items():
        if not (ART / f"item_{key}.png").exists():
            scene_swatch(pattern, rgb).save(OUT / f"item_{key}.png")
            written.append(f"item_{key}")
        if not (ART / f"view_{key}.png").exists():
            view = wallpaper_view(pattern)
            if view is not None:
                tinted(view, rgb).save(OUT / f"view_{key}.png")
                written.append(f"view_{key}")
    for key, rgb in FURS.items():
        if not (ART / f"item_{key}.png").exists():
            fur_swatch(rgb).save(OUT / f"item_{key}.png")
            written.append(f"item_{key}")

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
