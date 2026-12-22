#!/usr/bin/env python3
"""Export the hand-drawn camp figures and skeleton combat poses."""

import argparse
from pathlib import Path

from draw_building_sprites import Drawing, PALETTE as CAMP_PALETTE, png_bytes


OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "camp_units.png"
CELL = 48
PIXELS = CELL // 2
PALETTE = CAMP_PALETTE | {key: (*bytes.fromhex(rgb), 255) for key, rgb in {
    "a": "e1ac7b", "A": "f4c993", "c": "a9624b", "C": "d68b5e",
    "i": "6a8497", "I": "a4bfca", "L": "e4f1e4",
    "p": "51446f", "P": "77649b", "v": "ae99ce",
    "n": "b4a68e", "N": "ede0bd",
    "ink": "101218", "black": "202532", "steel": "56647d",
    "redShade": "8b162e", "red": "de223c", "redLight": "ff5964",
    "blueShade": "17388f", "blue": "2361e8", "blueLight": "6aaaff",
    "whiteShade": "adbfdb", "white": "fffefa",
    "plate": "283852", "plateLight": "425c7d", "silver": "8aacc5",
    "brass": "bf9149", "straw": "e7bc67", "strawLight": "ffdd91",
}.items()}


def sprite():
    return Drawing(PIXELS, PIXELS)


def legs(d, color="plate", stride=False):
    if stride:
        d.face(color, (8, 17), (12, 18), (9, 21), (5, 21), (5, 19), (7, 19), edge="ink")
        d.face(color, (12, 17), (16, 17), (17, 20), (19, 21), (19, 23), (15, 23), (13, 21), edge="ink")
        d.line("steel", (15, 21), (17, 21))
    else:
        d.face(color, (8, 17), (12, 17), (12, 22), (11, 23), (6, 23), (6, 21), (8, 20), edge="ink")
        d.face(color, (13, 17), (17, 17), (17, 21), (19, 21), (19, 23), (13, 23), edge="ink")
        d.line("steel", (8, 21), (10, 21))
        d.line("steel", (14, 21), (16, 21))


def tool(d, handle="B"):
    d.line("ink", (15, 20), (20, 9))
    d.line(handle, (15, 19), (19, 10))
    d.face("i", (17, 8), (19, 5), (22, 6), (23, 8), (23, 10), (20, 9), (18, 10), edge="ink")
    d.line("L", (19, 6), (21, 7))


def worker(skeleton=False):
    d = sprite()
    legs(d, "w" if skeleton else "blueShade")
    tool(d)
    cloth, trim = ("W", "g") if skeleton else ("blue", "blueLight")
    d.face(cloth, (7, 12), (13, 11), (17, 13), (17, 18), (14, 20), (7, 19), (5, 16), edge="ink")
    d.line(trim, (7, 14), (9, 13), (14, 14))
    d.line("ink", (7, 17), (12, 18), (15, 17))
    d.line("g", (11, 17), (12, 17))
    d.face("N" if skeleton else "A", (7, 7), (10, 4), (15, 4), (17, 7),
           (17, 11), (14, 13), (9, 12), (7, 10), edge="ink")
    if skeleton:
        d.line("w", (12, 11), (15, 11))
        d.face("brass", (4, 6), (8, 3), (11, 1), (14, 2), (16, 4),
               (19, 6), (18, 7), (10, 8), (5, 8), edge="ink")
        d.line("straw", (6, 6), (11, 2), (15, 5))
        d.line("strawLight", (7, 6), (11, 5), (14, 5))
        d.line("w", (8, 8), (11, 7), (15, 7))
        d.line("ink", (10, 9), (11, 9))
        d.line("ink", (14, 9), (15, 9))
    else:
        d.face("straw", (4, 6), (7, 5), (9, 2), (14, 2), (16, 4),
               (17, 5), (20, 6), (17, 8), (8, 8), (5, 7), edge="ink")
        d.line("strawLight", (8, 5), (10, 3), (13, 3))
        d.line("blueShade", (7, 6), (12, 6), (16, 5))
        d.line("brass", (15, 7), (17, 7), (18, 6))
        d.line("ink", (14, 9), (15, 9))
        d.line("c", (14, 11), (15, 11))
    d.face("N" if skeleton else "a", (13, 14), (16, 13), (18, 14),
           (18, 16), (16, 17), (13, 16), edge="ink")
    return d


def blade():
    d = sprite()
    legs(d, "redShade")
    d.face("e", (5, 13), (8, 11), (13, 11), (17, 14), (16, 19),
           (11, 20), (5, 19), (3, 17), edge="ink")
    d.line("redLight", (4, 17), (6, 15), (8, 14))
    d.face("red", (7, 13), (12, 11), (16, 13), (17, 16), (14, 19),
           (8, 19), (7, 16), edge="ink")
    d.line("brass", (8, 17), (11, 18), (15, 17))
    d.line("strawLight", (12, 18), (13, 18))
    d.face("redShade", (5, 8), (6, 5), (8, 3), (13, 2), (16, 4), (17, 7),
           (17, 10), (15, 12), (11, 13), (7, 11), edge="ink")
    d.face("red", (6, 7), (8, 4), (12, 3), (15, 5), (15, 6), (9, 8), edge="")
    d.line("redLight", (8, 5), (9, 4), (12, 4))
    d.face("A", (10, 8), (15, 7), (16, 8), (16, 10), (14, 11), (11, 11), edge="")
    d.line("ink", (14, 8), (15, 8))
    d.line("c", (11, 10), (12, 10))
    d.face("silver", (16, 14), (18, 8), (22, 4), (23, 5), (22, 10),
           (19, 15), edge="ink")
    d.line("white", (18, 12), (21, 8), (22, 6))
    d.line("brass", (16, 13), (21, 16))
    d.face("a", (13, 14), (16, 14), (18, 16), (17, 18), (14, 17), edge="ink")
    return d


def shield():
    d = sprite()
    legs(d, "black")
    d.face("blueShade", (5, 13), (9, 11), (14, 12), (17, 15), (16, 19),
           (7, 20), (4, 17), edge="ink")
    d.line("blueLight", (6, 14), (9, 13))
    d.face("blueShade", (5, 6), (7, 3), (11, 1), (15, 3), (17, 6),
           (17, 10), (15, 12), (9, 13), (5, 10), edge="ink")
    d.face("blue", (6, 7), (8, 4), (11, 2), (14, 4), (10, 6), (8, 9), edge="")
    d.line("blueLight", (6, 7), (8, 4), (11, 2), (13, 3))
    d.face("ink", (8, 7), (15, 6), (16, 8), (13, 10), (8, 10), edge="")
    d.line("whiteShade", (11, 8), (14, 7))
    d.line("blueLight", (10, 11), (13, 10), (15, 10))
    # Beveled bronze shield, with an inset painted enamel boss.
    d.face("W", (13, 12), (18, 10), (22, 12), (23, 16), (21, 20),
           (17, 22), (12, 19), (11, 15), edge="ink")
    d.line("g", (12, 15), (14, 12), (18, 11), (21, 12))
    d.line("w", (14, 19), (17, 21), (21, 19))
    d.face("blueShade", (17, 13), (20, 15), (19, 17), (17, 19), (15, 16), edge="B")
    d.line("blueLight", (17, 15), (17, 17))
    return d


def spark():
    d = sprite()
    legs(d, "p")
    d.face("p", (7, 12), (12, 11), (16, 13), (15, 17), (17, 21),
           (11, 21), (9, 19), (5, 21), (4, 18), (6, 16), (4, 15), edge="ink")
    d.line("v", (5, 15), (7, 13), (11, 14))
    d.line("t", (6, 18), (10, 19), (14, 17))
    d.face("A", (7, 6), (10, 4), (15, 5), (17, 8), (16, 11),
           (13, 13), (8, 12), (6, 10), edge="ink")
    d.face("P", (4, 8), (7, 5), (9, 2), (13, 1), (16, 3), (17, 5),
           (20, 6), (19, 7), (11, 9), (6, 9), edge="ink")
    d.line("v", (6, 8), (9, 5), (12, 2), (14, 2))
    d.line("brass", (8, 7), (13, 6), (16, 5))
    d.line("strawLight", (13, 6), (14, 5))
    d.line("ink", (13, 8), (15, 8))
    d.line("c", (13, 11), (15, 10))
    d.line("ink", (18, 22), (20, 8))
    d.line("B", (19, 20), (20, 10))
    d.face("R", (18, 7), (20, 3), (23, 4), (23, 7), (21, 10), (19, 9), edge="ink")
    d.line("T", (20, 6), (21, 4), (22, 5))
    d.face("a", (14, 13), (17, 14), (19, 12), (21, 13), (21, 15),
           (17, 17), (14, 16), edge="ink")
    return d


def guard(pose):
    d = sprite()
    legs(d, "black", pose == "stride")
    d.face("plate", (5, 12), (10, 11), (15, 11), (18, 14),
           (17, 18), (13, 20), (7, 19), (4, 16), edge="ink")
    d.face("silver", (3, 13), (5, 10), (9, 10), (11, 12), (10, 14), (5, 16), edge="ink")
    d.line("L", (4, 13), (6, 11), (8, 11))
    d.line("plateLight", (5, 15), (9, 13))
    d.face("steel", (10, 13), (15, 12), (16, 15), (14, 17), (10, 17), (9, 15), edge="ink")
    d.line("N", (11, 14), (14, 13))
    d.line("n", (11, 16), (14, 15))
    d.line("redShade", (8, 17), (12, 19), (15, 18))
    d.line("red", (9, 17), (12, 18))
    d.face("n", (6, 5), (9, 2), (14, 2), (17, 4), (18, 8),
           (16, 11), (13, 11), (12, 13), (8, 12), (6, 9), edge="ink")
    d.face("N", (7, 6), (9, 4), (14, 3), (16, 4), (17, 7),
           (16, 9), (12, 10), (9, 11), (7, 9), edge="")
    d.line("ink", (9, 7), (11, 7), (11, 8), (9, 8))
    d.line("ink", (14, 6), (16, 6), (16, 8), (14, 8))
    d.line("redLight", (15, 7), (15, 7))
    d.line("ink", (10, 10), (12, 11), (15, 10))
    d.line("white", (11, 11), (12, 11))
    d.line("w", (12, 9), (12, 9))
    d.face("plateLight", (5, 7), (5, 4), (8, 1), (11, 0), (15, 1),
           (17, 3), (18, 5), (15, 4), (12, 5), (9, 4), (8, 7), (6, 8), edge="ink")
    d.line("silver", (6, 5), (8, 3), (11, 1), (14, 2))
    d.line("whiteShade", (8, 3), (10, 2))
    d.line("brass", (12, 4), (14, 3), (16, 4))
    if pose == "ready":
        d.face("I", (17, 13), (17, 5), (18, 3), (22, 3), (21, 9), (19, 13), edge="ink")
        d.line("L", (19, 4), (21, 4), (20, 8))
        d.line("B", (16, 13), (20, 14))
        d.face("N", (14, 14), (17, 13), (19, 14), (19, 16), (16, 17), (14, 16), edge="ink")
    elif pose == "strike":
        d.face("I", (17, 15), (20, 12), (23, 11), (23, 14), (21, 17), (17, 18), edge="ink")
        d.line("L", (20, 14), (22, 12))
        d.line("B", (17, 15), (18, 18))
        d.face("N", (13, 14), (16, 14), (18, 16), (17, 18), (14, 17), edge="ink")
    else:
        d.face("I", (16, 17), (18, 12), (22, 10), (23, 12), (21, 17), (18, 19), edge="ink")
        d.line("L", (19, 13), (22, 11))
        d.line("B", (16, 17), (20, 19))
        d.face("N", (13, 14), (16, 14), (18, 16), (17, 18), (14, 17), edge="ink")
    return d


def archer(pose):
    d = sprite()
    legs(d, "p", pose == "stride")
    d.face("p", (6, 11), (13, 11), (16, 13), (16, 17), (15, 20),
           (12, 20), (9, 18), (6, 20), (4, 18), (5, 15), (4, 13), edge="ink")
    d.line("v", (5, 14), (7, 12), (11, 13))
    d.line("t", (6, 17), (10, 18), (14, 17))
    d.face("n", (7, 6), (10, 3), (14, 3), (17, 6), (17, 9),
           (15, 12), (10, 13), (7, 11), edge="ink")
    d.face("N", (9, 7), (13, 5), (16, 6), (16, 8), (14, 11), (11, 12), (9, 10), edge="")
    d.line("ink", (11, 8), (14, 7), (14, 9), (11, 9))
    d.line("redLight", (13, 8), (13, 8))
    d.line("ink", (13, 11), (15, 10))
    d.face("r", (5, 10), (6, 6), (13, 4), (14, 6), (10, 7), (8, 10), edge="ink")
    d.face("brass", (3, 6), (7, 4), (10, 1), (12, 0), (15, 3), (19, 5),
           (18, 6), (11, 7), (5, 7), edge="ink")
    d.face("straw", (5, 6), (10, 2), (12, 1), (15, 4), (11, 5), edge="")
    d.line("strawLight", (7, 5), (10, 3), (12, 2))
    d.line("p", (7, 6), (12, 5), (16, 5))
    d.face("W", (4, 10), (6, 9), (8, 13), (7, 15), (4, 13), edge="ink")
    d.line("L", (4, 9), (6, 11))
    d.face("B", (17, 7), (20, 8), (23, 12), (23, 15), (21, 18), (17, 21),
           (18, 18), (20, 16), (21, 13), (19, 10), edge="ink")
    d.line("g", (19, 9), (22, 13), (21, 16))
    if pose == "ready":
        d.line("L", (18, 8), (13, 13), (18, 19))
        d.line("I", (13, 13), (23, 13))
        d.face("N", (10, 12), (13, 12), (15, 13), (14, 15), (11, 15), edge="ink")
        d.face("n", (15, 15), (20, 13), (22, 13), (22, 15), (18, 16), (15, 17), edge="ink")
    else:
        d.line("I", (18, 8), (18, 19))
        wrist = 20 if pose == "strike" else 18
        d.face("N", (10, 12), (14, 13), (wrist, 12), (wrist, 15), (15, 16),
               (11, 16), (9, 14), edge="ink")
    return d


def dark_marshal():
    d = sprite()
    legs(d, "ink")
    d.face("p", (4, 10), (13, 8), (17, 12), (18, 18), (19, 21),
           (13, 22), (8, 20), (3, 22), (1, 20), (3, 16), edge="ink")
    d.line("P", (3, 20), (5, 16), (5, 13))
    d.face("plate", (7, 10), (14, 9), (18, 11), (18, 16),
           (15, 19), (8, 19), (5, 16), (5, 13), edge="ink")
    d.face("plateLight", (1, 13), (2, 9), (4, 5), (6, 8), (9, 7), (11, 11),
           (10, 14), (5, 16), (2, 15), edge="ink")
    d.line("silver", (2, 12), (4, 7), (5, 10), (8, 9))
    d.line("brass", (4, 14), (7, 13), (9, 11))
    d.line("redLight", (6, 12), (7, 11))
    d.face("plateLight", (11, 12), (16, 11), (17, 13), (16, 16), (13, 18), (10, 16), edge="black")
    d.line("silver", (11, 14), (13, 13), (16, 13))
    d.line("g", (12, 16), (13, 16))
    d.face("black", (6, 5), (7, 2), (10, 1), (14, 1), (16, 3), (19, 4),
           (19, 6), (17, 8), (17, 10), (14, 13), (9, 12), (6, 9), edge="ink")
    d.face("silver", (7, 5), (8, 3), (10, 2), (11, 4), (13, 2), (15, 4),
           (17, 4), (17, 6), (12, 6), (9, 7), edge="plate")
    d.line("whiteShade", (8, 5), (10, 3))
    d.line("red", (9, 8), (11, 8))
    d.line("redLight", (13, 8), (16, 7))
    d.line("steel", (10, 10), (13, 11), (15, 10))
    d.line("ink", (17, 21), (21, 10))
    d.line("B", (18, 19), (21, 12))
    d.face("plateLight", (18, 10), (18, 7), (20, 6), (23, 7), (23, 10), (21, 12), edge="ink")
    d.line("silver", (19, 8), (21, 7), (22, 8))
    d.line("redLight", (21, 9), (22, 9))
    d.face("plate", (15, 14), (18, 14), (20, 16), (19, 18), (16, 18), (14, 16), edge="ink")
    d.line("silver", (16, 15), (18, 15))
    return d


def atlas():
    # Keep the game's 48 px cells. Each manually placed pixel occupies 2×2 texels.
    sheet = Drawing(CELL * 8, CELL * 4)

    def place(column, frame, drawing):
        x, y = column * CELL, frame * CELL
        for offset, row in enumerate(drawing.rows):
            pixels = [pixel for pixel in row for _ in range(2)]
            for scanline in (y + 2 * offset, y + 2 * offset + 1):
                sheet.rows[scanline][x:x + CELL] = pixels

    for column, drawing in enumerate((worker(), blade(), shield(), spark(), guard("idle"),
                                      archer("idle"), worker(skeleton=True), dark_marshal())):
        place(column, 0, drawing)
    for frame, pose in enumerate(("stride", "ready", "strike"), start=1):
        place(4, frame, guard(pose))
        place(5, frame, archer(pose))
    return sheet.rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--preview", type=Path)
    args = parser.parse_args()
    from export_pack_graphics import draft_asset, read_png, preview_png
    data = draft_asset("camp_units.png")
    if args.check:
        if not OUTPUT.exists() or read_png(OUTPUT) != read_png(data):
            parser.error(f"{OUTPUT} differs from the hand-drawn source")
    else:
        OUTPUT.write_bytes(data)
    if args.preview:
        args.preview.write_bytes(preview_png(data,3))
