#!/usr/bin/env python3
"""Export the hand-drawn camp figures and skeleton combat poses."""

import argparse
from pathlib import Path

from draw_building_sprites import Drawing, PALETTE as CAMP_PALETTE, png_bytes


OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "camp_units.png"
CELL = 48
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
}.items()}


def boots(d, stride=False, hero=False):
    if stride:
        d.face("S", (16, 34), (22, 36), (17, 41), (14, 43), (9, 43), (9, 40), (13, 39))
        d.face("D", (24, 34), (28, 35), (29, 40), (35, 43), (35, 46), (28, 46), (25, 42))
        d.line("m", (15, 39), (12, 40), (10, 41))
        d.line("i", (28, 42), (31, 44), (33, 44))
    else:
        d.face("black" if hero else "S", (17, 34), (23, 35), (22, 43), (19, 45), (12, 45), (12, 42), (16, 41))
        d.face("ink" if hero else "D", (23, 34), (29, 34), (28, 42), (32, 44), (32, 46), (25, 46), (23, 44))
        d.line("steel" if hero else "m", (17, 42), (15, 43), (13, 43))
        d.line("steel" if hero else "i", (25, 43), (29, 44), (30, 44))


def worker(skeleton=False):
    d = Drawing(CELL, CELL)
    boots(d, hero=not skeleton)
    d.face("w", (29, 30), (33, 26), (37, 15), (39, 15), (39, 19), (34, 28), (31, 34))
    d.line("B", (31, 31), (36, 20), (38, 17))
    d.face("i", (31, 14), (34, 12), (40, 13), (44, 17), (44, 19), (39, 16), (35, 16), (31, 19))
    d.line("I", (33, 14), (38, 14), (42, 16))
    d.face("e" if skeleton else "blueShade", (16, 23), (26, 23), (30, 26), (29, 34),
           (25, 39), (15, 37), (12, 34), (12, 28))
    d.face("C" if skeleton else "blue", (14, 25), (18, 24), (19, 30), (24, 30),
           (25, 25), (28, 26), (27, 35), (22, 37), (15, 35))
    d.line("w", (15, 34), (22, 35), (26, 34))
    d.face("n" if skeleton else "a", (24, 28), (31, 26), (34, 27), (34, 30), (27, 33), (24, 32))
    d.face("N" if skeleton else "A", (15, 15), (25, 14), (29, 16), (29, 22), (25, 26), (18, 25), (15, 22))
    d.line("O", (24, 19), (25, 19))
    if skeleton:
        d.line("O", (18, 19), (20, 19), (20, 20))
        d.line("g", (24, 19), (24, 19))
        d.line("n", (20, 23), (26, 23))
    else:
        d.line("a", (17, 20), (18, 23), (22, 24))
        d.line("c", (25, 23), (27, 22))
    d.face("C" if skeleton else "whiteShade", (11, 16), (14, 15), (16, 10), (23, 9),
           (28, 11), (30, 15), (33, 16), (32, 18), (13, 18))
    d.line("g" if skeleton else "white", (16, 13), (18, 11), (23, 11))
    d.line("W" if skeleton else "red", (16, 16), (28, 16))
    if not skeleton:
        d.line("red", (15, 25), (20, 27), (24, 26))
        d.line("redShade", (20, 28), (23, 29))
        d.line("blueLight", (17, 31), (16, 34), (20, 35))
        d.line("white", (33, 13), (38, 13), (41, 15))
    return d


def blade():
    d = Drawing(CELL, CELL)
    boots(d, hero=True)
    d.face("redShade", (19, 19), (28, 21), (32, 26), (28, 39), (23, 40), (20, 35),
           (14, 39), (12, 36), (14, 26))
    d.face("red", (18, 21), (27, 22), (29, 26), (24, 32), (15, 31), (14, 27), edge="")
    d.line("redLight", (16, 25), (20, 23), (25, 24))
    d.line("ink", (16, 32), (23, 33), (28, 31))
    d.face("red", (21, 8), (26, 8), (30, 12), (31, 18), (26, 23), (17, 22), (15, 17), (16, 12))
    d.line("redLight", (17, 14), (18, 12), (21, 10), (25, 10))
    d.face("a", (21, 14), (29, 14), (29, 17), (22, 17), edge="redShade")
    d.line("O", (26, 15), (27, 15))
    d.line("red", (21, 19), (27, 19), (29, 18))
    d.face("whiteShade", (34, 29), (36, 21), (44, 12), (44, 17), (39, 27), (36, 31))
    d.line("white", (37, 22), (43, 15))
    d.line("steel", (37, 27), (40, 21))
    d.line("ink", (33, 33), (37, 27))
    d.line("white", (32, 27), (38, 31))
    d.face("a", (27, 26), (32, 28), (34, 28), (35, 31), (32, 33), (28, 32), (26, 30))
    d.line("white", (16, 26), (19, 24), (22, 24))
    d.line("redShade", (15, 35), (21, 36), (23, 37))
    return d


def shield():
    d = Drawing(CELL, CELL)
    boots(d, hero=True)
    d.face("blueShade", (14, 23), (21, 19), (31, 21), (35, 25), (33, 36), (25, 39),
           (16, 38), (11, 32), (11, 26))
    d.line("steel", (13, 27), (16, 24), (23, 24))
    d.face("steel", (16, 20), (16, 13), (19, 9), (25, 8), (31, 10), (33, 14), (32, 21), (27, 24), (21, 24))
    d.line("whiteShade", (17, 16), (19, 12), (23, 10), (27, 10))
    d.line("white", (20, 13), (22, 11))
    d.face("blueShade", (21, 16), (31, 14), (31, 18), (23, 19))
    d.line("A", (25, 17), (29, 16))
    d.line("O", (28, 16), (28, 17))
    d.face("whiteShade", (27, 23), (36, 21), (43, 24), (42, 34), (35, 41), (29, 38), (25, 31))
    d.line("whiteShade", (27, 25), (36, 22), (42, 25))
    d.line("steel", (42, 25), (41, 33), (35, 39))
    d.face("blue", (34, 25), (38, 29), (35, 35), (31, 30), edge="")
    d.line("red", (35, 27), (35, 32))
    d.line("white", (33, 30), (37, 29))
    d.line("white", (28, 25), (35, 23), (41, 25))
    d.line("red", (33, 29), (37, 29))
    d.line("blueLight", (13, 29), (16, 27), (20, 27))
    return d


def spark():
    d = Drawing(CELL, CELL)
    boots(d, hero=True)
    d.face("ink", (34, 42), (38, 13), (40, 13), (37, 42), (36, 45), (34, 45))
    d.line("steel", (35, 42), (39, 16))
    d.face("blue", (36, 11), (40, 6), (43, 9), (42, 14), (38, 18), (35, 15))
    d.line("blueLight", (37, 13), (40, 8), (41, 9))
    d.line("white", (39, 12), (40, 11))
    d.face("ink", (18, 19), (28, 19), (32, 24), (29, 32), (32, 41), (24, 43),
           (21, 39), (16, 42), (10, 40), (14, 30), (12, 25))
    d.face("black", (16, 23), (22, 21), (26, 23), (23, 32), (20, 36), (13, 39), (15, 32), edge="")
    d.line("blueLight", (14, 27), (18, 24), (22, 25))
    d.line("blue", (18, 31), (21, 34), (25, 32))
    d.line("white", (21, 32), (22, 32))
    d.face("black", (14, 18), (16, 12), (19, 8), (24, 6), (29, 9), (31, 14), (29, 21), (24, 24), (16, 22))
    d.line("blueLight", (16, 17), (18, 13), (20, 10), (24, 8))
    d.face("a", (22, 14), (28, 12), (29, 16), (27, 20), (23, 21), (20, 19), (20, 16), edge="ink")
    d.line("O", (25, 15), (26, 15))
    d.line("blueLight", (25, 20), (27, 19))
    d.face("a", (28, 24), (32, 26), (35, 24), (38, 24), (38, 28), (34, 30), (28, 29))
    d.line("blue", (15, 16), (17, 12), (21, 8), (24, 7))
    d.line("blue", (16, 26), (20, 24), (24, 25))
    d.line("red", (22, 24), (25, 25), (28, 23))
    d.line("white", (37, 13), (39, 11), (40, 11))
    return d


def guard(pose):
    d = Drawing(CELL, CELL)
    boots(d, pose == "stride")
    d.face("e", (12, 23), (22, 20), (32, 24), (31, 35), (25, 39), (13, 36), (10, 29))
    d.face("c", (11, 26), (14, 22), (19, 23), (21, 29), (17, 31), (11, 30))
    d.line("C", (12, 27), (15, 24), (17, 24))
    d.face("D", (20, 24), (27, 24), (31, 27), (28, 34), (21, 35), (17, 31))
    d.line("n", (21, 26), (20, 29), (24, 31))
    d.line("n", (25, 26), (25, 29), (28, 28))
    d.line("C", (17, 35), (23, 36), (28, 34))
    d.face("n", (15, 13), (28, 11), (32, 14), (31, 21), (27, 22),
           (27, 25), (20, 25), (16, 21), (14, 20))
    d.line("N", (16, 15), (20, 14), (26, 14), (29, 15))
    d.face("D", (18, 15), (23, 16), (22, 19), (18, 19))
    d.face("D", (26, 16), (31, 15), (30, 19), (26, 19))
    d.line("g", (28, 17), (29, 17))
    d.line("O", (24, 19), (24, 21))
    d.line("w", (20, 22), (23, 23), (27, 22))
    d.line("N", (21, 23), (22, 23))
    d.face("i", (13, 14), (14, 10), (19, 7), (26, 5), (30, 7), (33, 12), (29, 14), (19, 13))
    d.face("N", (16, 12), (13, 10), (10, 6), (10, 3), (13, 6), (17, 7), (20, 9))
    d.line("I", (17, 12), (24, 8), (28, 8))
    d.line("c", (22, 12), (29, 12), (31, 11))
    d.line("g", (26, 11), (26, 11))
    if pose == "ready":
        d.face("I", (32, 25), (34, 12), (37, 3), (39, 6), (39, 15), (36, 25))
        d.line("L", (35, 19), (38, 7))
        d.line("g", (30, 24), (38, 26))
        d.face("N", (28, 28), (31, 25), (35, 26), (36, 29), (32, 31), (29, 31))
    elif pose == "strike":
        d.face("I", (34, 30), (40, 26), (47, 25), (47, 28), (39, 32), (34, 33))
        d.line("L", (39, 28), (45, 27))
        d.line("g", (34, 28), (35, 34))
        d.face("N", (27, 27), (33, 28), (35, 30), (33, 33), (28, 33), (26, 30))
    else:
        d.face("I", (33, 34), (38, 25), (45, 21), (45, 24), (41, 30), (36, 36))
        d.line("L", (38, 28), (44, 23))
        d.line("g", (31, 32), (38, 36))
        d.face("N", (28, 27), (31, 27), (34, 32), (32, 35), (29, 34), (27, 31))
    return d


def archer(pose):
    d = Drawing(CELL, CELL)
    boots(d, pose == "stride")
    d.face("e", (16, 20), (26, 21), (29, 26), (26, 34), (30, 40), (23, 39),
           (19, 36), (14, 40), (9, 38), (12, 29), (11, 24))
    d.face("E", (14, 24), (21, 23), (26, 26), (22, 34), (16, 35), (11, 37), edge="")
    d.line("u", (12, 27), (16, 25), (20, 26))
    d.line("t", (13, 35), (18, 33), (24, 34))
    d.face("n", (16, 14), (25, 11), (30, 13), (30, 18), (26, 22), (25, 24), (19, 23), (15, 20))
    d.line("N", (21, 15), (25, 14), (28, 14))
    d.face("D", (24, 16), (29, 15), (29, 18), (24, 19))
    d.line("g", (27, 16), (28, 16))
    d.line("O", (22, 21), (25, 21), (26, 20))
    d.face("E", (12, 19), (12, 14), (15, 9), (21, 6), (25, 6), (30, 10),
           (30, 13), (24, 12), (19, 16), (19, 20), (22, 23), (18, 25), (14, 23))
    d.line("u", (14, 17), (15, 13), (18, 10), (22, 8), (25, 8))
    d.line("U", (17, 12), (20, 10))
    d.face("w", (13, 27), (10, 24), (8, 19), (10, 17), (14, 19), (17, 25))
    d.line("B", (10, 18), (13, 21), (14, 24))
    d.line("I", (8, 17), (12, 21))
    d.line("i", (7, 19), (11, 22))
    d.face("b", (33, 14), (39, 17), (43, 24), (43, 28), (40, 35), (34, 40),
           (35, 36), (39, 32), (41, 27), (40, 22), (36, 18))
    d.line("B", (36, 17), (40, 21), (42, 26), (41, 31), (37, 36))
    if pose == "ready":
        d.line("I", (34, 15), (27, 26), (34, 38))
        d.line("g", (26, 26), (41, 26))
        d.line("L", (39, 25), (41, 26), (39, 27))
        d.face("N", (19, 25), (25, 24), (28, 25), (29, 27), (25, 29), (20, 29))
        d.face("n", (28, 28), (37, 25), (40, 25), (41, 27), (38, 29), (30, 31))
    else:
        d.line("I", (34, 15), (34, 38))
        if pose == "strike":
            d.face("N", (20, 25), (26, 25), (33, 24), (37, 24), (39, 27), (36, 29), (26, 30), (21, 28))
        else:
            d.face("N", (20, 25), (25, 26), (32, 27), (35, 25), (37, 27), (35, 30), (26, 31), (21, 29))
    return d


def dark_marshal():
    d = Drawing(CELL, CELL)
    # Wide greaves, layered shoulder plates and a broken crown crest.
    d.face("ink", (14, 32), (22, 34), (22, 45), (11, 45), (10, 42), (13, 39), edge="ink")
    d.face("black", (24, 33), (31, 32), (33, 42), (36, 45), (35, 46), (23, 46), (22, 41), edge="ink")
    d.line("plateLight", (14, 41), (18, 39), (20, 39))
    d.line("plateLight", (25, 42), (30, 42), (33, 44))
    d.face("ink", (13, 21), (31, 20), (35, 26), (32, 37), (24, 40), (13, 37), (9, 29), edge="ink")
    d.face("plate", (18, 21), (27, 21), (31, 24), (29, 32), (24, 35), (15, 32), (14, 25), edge="black")
    d.line("silver", (17, 25), (22, 23), (26, 24))
    d.line("plateLight", (17, 29), (23, 30), (28, 28))
    d.line("steel", (16, 34), (22, 36), (28, 34))
    d.line("red", (21, 35), (24, 35))
    d.face("plate", (6, 24), (10, 19), (17, 21), (18, 26), (13, 29), (7, 28), edge="ink")
    d.line("silver", (8, 23), (11, 21), (15, 22))
    d.face("plate", (28, 22), (33, 19), (38, 22), (38, 28), (33, 30), (28, 26), edge="ink")
    d.line("silver", (30, 22), (33, 21), (36, 23))
    d.face("plate", (13, 9), (16, 5), (22, 5), (26, 8), (31, 6), (32, 12),
           (31, 19), (26, 23), (18, 21), (13, 17), edge="ink")
    d.face("silver", (14, 12), (9, 9), (8, 4), (12, 8), (17, 9), edge="ink")
    d.line("whiteShade", (10, 7), (12, 9), (15, 10))
    d.line("plateLight", (17, 9), (21, 7), (25, 10), (29, 9))
    d.face("ink", (17, 14), (25, 14), (30, 12), (29, 17), (23, 18), (17, 17), edge="ink")
    d.line("red", (20, 15), (25, 15), (28, 14))
    d.line("redLight", (24, 15), (26, 15))
    d.line("steel", (19, 19), (23, 20), (27, 19))
    # Point-down broadblade, with an offset fuller and a silver cutting edge.
    d.face("plateLight", (36, 28), (41, 28), (45, 40), (44, 46), (39, 43), (34, 32), edge="ink")
    d.line("silver", (40, 30), (43, 40), (43, 44))
    d.line("plate", (37, 32), (40, 41))
    d.line("redShade", (34, 31), (42, 28))
    d.face("black", (32, 25), (36, 25), (39, 28), (36, 31), (32, 30), edge="ink")
    d.line("steel", (33, 27), (36, 28))
    return d


def atlas():
    sheet = Drawing(CELL * 8, CELL * 4)
    for column, drawing in enumerate((worker(), blade(), shield(), spark(), guard("idle"),
                                      archer("idle"), worker(skeleton=True), dark_marshal())):
        for y, row in enumerate(drawing.rows):
            sheet.rows[y][column * CELL:(column + 1) * CELL] = row
    for index, pose in enumerate(("stride", "ready", "strike"), start=1):
        for column, drawing in ((4, guard(pose)), (5, archer(pose))):
            for y, row in enumerate(drawing.rows, start=index * CELL):
                sheet.rows[y][column * CELL:(column + 1) * CELL] = row
    return sheet.rows


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--preview", type=Path)
    args = parser.parse_args()
    rows = atlas()
    data = png_bytes(rows, palette=PALETTE)
    if args.check:
        if not OUTPUT.exists() or OUTPUT.read_bytes() != data:
            parser.error(f"{OUTPUT} differs from the hand-drawn source")
    else:
        OUTPUT.write_bytes(data)
    if args.preview:
        args.preview.write_bytes(png_bytes(rows, scale=3, background=(52, 83, 52, 255), palette=PALETTE))
