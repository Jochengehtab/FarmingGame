#!/usr/bin/env python3
"""Rasterize the hand-drawn building plans for both camps at native resolution."""

import argparse
from pathlib import Path

from draw_character_sprites import png_bytes


OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "camp_buildings.png"
CELL_WIDTH, CELL_HEIGHT = 64, 56
PALETTE = {
    ".": (0, 0, 0, 0),
    **{key: (*bytes.fromhex(rgb), 255) for key, rgb in {
        "O": "242938", "D": "404657", "S": "606575", "m": "85858a",
        "s": "a39c88", "l": "bdb39a", "H": "dbccb0", "w": "564037",
        "W": "865a40", "b": "ad794f", "B": "d7a16b", "g": "ffd18a",
        "r": "24515c", "R": "317b82", "t": "4ca39c", "T": "95daca",
        "e": "593141", "E": "8d4353", "u": "bc6265", "U": "eca18a",
    }.items()},
}


class Drawing:
    def __init__(self, width, height):
        self.rows = [["."] * width for _ in range(height)]

    def line(self, color, *points):
        for (x, y), (end_x, end_y) in zip(points, points[1:]):
            dx, dy = end_x - x, end_y - y
            steps = max(abs(dx), abs(dy), 1)
            for step in range(steps + 1):
                self.rows[y + round(dy * step / steps)][x + round(dx * step / steps)] = color

    def face(self, color, *points, edge="O"):
        # Fill horizontal spans between the edges of a hand-drawn polygon.
        closed = (*points, points[0])
        for y in range(min(p[1] for p in points), max(p[1] for p in points) + 1):
            crossings = sorted(
                x1 + (x2 - x1) * (y - y1) / (y2 - y1)
                for (x1, y1), (x2, y2) in zip(closed, closed[1:])
                if min(y1, y2) <= y < max(y1, y2)
            )
            for left, right in zip(crossings[::2], crossings[1::2]):
                self.line(color, (round(left), y), (round(right), y))
        self.line(edge or color, *closed)


def hall():
    d = Drawing(58, 52)
    d.face("S", (6, 41), (26, 34), (52, 39), (52, 43), (29, 51), (6, 46))
    d.face("l", (10, 23), (31, 30), (31, 47), (10, 41))
    d.face("m", (31, 30), (48, 23), (48, 41), (31, 47))
    d.line("s", (11, 33), (30, 39))
    d.line("H", (11, 37), (17, 39))
    d.line("H", (23, 43), (28, 44))
    d.line("s", (35, 37), (43, 34))
    d.line("S", (38, 42), (47, 39))
    d.face("D", (13, 28), (20, 30), (20, 36), (13, 34))
    d.line("g", (15, 30), (18, 31))
    d.line("s", (13, 35), (20, 37))
    d.face("D", (41, 29), (46, 27), (46, 33), (41, 35))
    d.line("g", (42, 30), (44, 29))
    d.face("w", (23, 44), (23, 37), (27, 34), (33, 35), (35, 38), (35, 45), (30, 47))
    d.line("B", (24, 43), (24, 38), (27, 35), (32, 36))
    d.line("W", (28, 37), (28, 44))
    d.line("b", (32, 38), (32, 44))
    d.line("g", (31, 41), (32, 41))
    d.line("H", (22, 46), (30, 49), (36, 47))
    d.face("r", (4, 22), (23, 9), (34, 9), (54, 21), (52, 25), (32, 34), (6, 26))
    d.face("t", (4, 22), (23, 9), (34, 9), (32, 30), edge="r")
    d.face("R", (34, 9), (54, 21), (32, 30), edge="r")
    d.line("T", (6, 22), (24, 10), (33, 10))
    d.line("R", (11, 19), (30, 24))
    d.line("R", (16, 15), (31, 19))
    d.line("t", (36, 15), (42, 18), (46, 20))
    d.line("r", (35, 24), (43, 21), (49, 21))
    d.line("T", (7, 23), (16, 26), (24, 28), (31, 30))
    d.line("t", (34, 29), (49, 23))
    d.line("w", (26, 10), (26, 1))
    d.face("R", (27, 1), (38, 2), (35, 5), (38, 7), (27, 6))
    d.line("T", (28, 2), (35, 3))
    return d


def barracks():
    d = Drawing(46, 38)
    d.face("S", (3, 27), (19, 21), (42, 28), (42, 32), (28, 37), (3, 31))
    d.face("l", (6, 16), (27, 22), (27, 34), (6, 29))
    d.face("m", (27, 22), (39, 16), (39, 29), (27, 34))
    d.line("W", (7, 28), (26, 33), (38, 28))
    d.line("w", (7, 20), (7, 28))
    d.line("w", (18, 23), (18, 31))
    d.line("w", (28, 25), (28, 32))
    d.line("w", (38, 21), (38, 29))
    d.face("D", (20, 26), (25, 27), (25, 33), (20, 32))
    d.line("B", (20, 31), (20, 26), (24, 27))
    d.face("r", (2, 17), (12, 12), (18, 4), (33, 9), (43, 17), (42, 21), (27, 28), (3, 21))
    d.face("t", (2, 17), (12, 12), (18, 4), (33, 9), (27, 24), edge="r")
    d.face("R", (33, 9), (43, 17), (27, 24), edge="r")
    d.line("T", (4, 17), (13, 12), (19, 5), (32, 9))
    d.line("R", (12, 15), (30, 20))
    d.line("T", (7, 19), (23, 24), (27, 25))
    d.line("t", (31, 23), (40, 19))
    d.face("R", (9, 23), (15, 24), (15, 28), (12, 30), (9, 27))
    d.line("g", (12, 25), (12, 27))
    d.line("D", (31, 29), (36, 27))
    d.line("H", (33, 27), (33, 23))
    d.line("H", (36, 26), (36, 22))
    return d


def mine():
    d = Drawing(46, 36)
    d.face("w", (2, 28), (18, 22), (42, 26), (44, 30), (29, 35), (8, 33))
    d.face("m", (3, 24), (5, 15), (13, 10), (17, 6), (27, 5), (32, 11),
           (39, 13), (42, 21), (39, 28), (28, 31), (10, 29))
    d.face("s", (6, 16), (13, 11), (17, 7), (25, 6), (29, 10), (20, 14), (12, 16), edge="")
    d.face("S", (29, 11), (34, 13), (38, 14), (41, 21), (38, 27), (31, 29), (33, 20), edge="")
    d.line("H", (6, 16), (13, 12), (18, 8), (23, 7))
    d.line("S", (7, 18), (12, 19), (16, 16))
    d.line("s", (5, 24), (9, 23), (12, 24))
    d.line("D", (34, 16), (37, 17), (40, 22))
    d.line("m", (34, 25), (38, 23))
    d.face("O", (12, 28), (13, 20), (17, 15), (24, 16), (29, 21), (29, 30))
    d.line("D", (15, 26), (21, 21), (26, 23))
    d.face("W", (10, 27), (12, 18), (16, 14), (25, 15), (31, 20), (31, 29),
           (28, 30), (28, 21), (24, 18), (17, 17), (15, 20), (14, 29))
    d.line("B", (12, 26), (14, 19), (17, 15), (24, 16), (29, 20))
    d.line("b", (29, 21), (29, 27))
    d.line("g", (13, 21), (13, 22))
    d.face("R", (29, 20), (34, 21), (34, 24), (31, 25), (29, 23))
    d.line("T", (30, 21), (33, 22))
    d.line("W", (14, 31), (25, 34))
    d.line("W", (17, 28), (29, 31))
    d.line("s", (20, 25), (17, 28), (13, 31), (10, 33))
    d.line("H", (24, 26), (22, 29), (19, 32), (16, 34))
    d.face("D", (27, 29), (32, 25), (38, 27), (37, 31), (33, 33), (28, 32))
    d.line("m", (28, 29), (33, 27), (37, 28))
    d.line("g", (31, 28), (34, 28), (35, 27))
    return d


def tower():
    d = Drawing(36, 46)
    d.face("S", (3, 37), (16, 31), (32, 37), (32, 40), (18, 45), (3, 41))
    d.face("l", (7, 16), (18, 20), (18, 42), (7, 38))
    d.face("m", (18, 20), (28, 16), (28, 38), (18, 42))
    d.line("s", (8, 23), (17, 26))
    d.line("s", (8, 30), (17, 33))
    d.line("H", (8, 34), (12, 35))
    d.line("S", (19, 31), (26, 28))
    d.line("S", (19, 39), (27, 36))
    d.face("w", (11, 39), (11, 35), (13, 33), (16, 35), (16, 41))
    d.line("b", (12, 39), (12, 35), (13, 34))
    d.face("D", (22, 33), (22, 29), (24, 28), (24, 32))
    d.line("g", (23, 31), (23, 31))
    d.face("D", (4, 14), (18, 8), (31, 13), (31, 20), (18, 25), (4, 20))
    d.face("s", (4, 14), (18, 19), (18, 23), (4, 18))
    d.face("m", (18, 19), (31, 13), (31, 18), (18, 23))
    d.face("l", (4, 15), (4, 11), (8, 12), (8, 15), (11, 16), (11, 13),
           (15, 14), (15, 17), (18, 18), (18, 15), (21, 14), (21, 19), (18, 21), (4, 17))
    d.face("m", (23, 18), (23, 13), (26, 12), (26, 15), (28, 14), (28, 11), (31, 10), (31, 15))
    d.line("H", (5, 12), (7, 13))
    d.line("H", (12, 14), (14, 15))
    d.line("H", (19, 16), (20, 15))
    d.line("w", (16, 13), (16, 1))
    d.face("R", (17, 1), (27, 2), (24, 4), (27, 6), (17, 5))
    d.line("T", (18, 2), (24, 3))
    d.face("R", (11, 21), (16, 23), (16, 29), (14, 31), (11, 28))
    d.line("T", (12, 23), (12, 27))
    d.line("g", (14, 25), (14, 26))
    return d


def atlas():
    buildings = [hall(), barracks(), mine(), tower()]
    sheet = Drawing(CELL_WIDTH * len(buildings), CELL_HEIGHT * 2)
    enemy_colors = str.maketrans("rRtT", "eEuU")
    for column, building in enumerate(buildings):
        x = column * CELL_WIDTH
        for y, row in enumerate(building.rows):
            sheet.rows[y][x:x + len(row)] = row
            sheet.rows[y + CELL_HEIGHT][x:x + len(row)] = "".join(row).translate(enemy_colors)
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
