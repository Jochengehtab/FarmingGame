#!/usr/bin/env python3
"""Hand-drawn ore cart. Rows encode the rail slope and cargo, columns the wheel phase."""

import argparse
from pathlib import Path

from draw_building_sprites import Drawing, PALETTE
from pixel_png import png_bytes

OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "mine_cart.png"
WIDTH, HEIGHT = 26, 28
COLORS = {**PALETTE, "a": (220, 124, 39, 255), "A": (255, 191, 68, 255),
          "Y": (255, 246, 177, 255), "c": (100, 55, 34, 255)}


def cart(slope, load, phase):
    d = Drawing(WIDTH, HEIGHT)
    # Front and far edges of the tub stay vertical above the axles.
    left, right = -slope, slope
    d.face("D", (4, 17+left), (9, 14+left), (22, 14+right), (19, 20+right), (5, 20+left))
    d.face("S", (1, 10+left), (6, 6+left), (24, 6+right), (20, 11+right))
    d.face("O", (4, 10+left), (7, 7+left), (22, 7+right), (19, 11+right))
    d.line("l", (6, 6+left), (23, 6+right))
    d.line("m", (3, 10+left), (6, 7+left))

    def rock(x, y):
        d.face("a", (x-4, y+1), (x-2, y-3), (x+2, y-3), (x+4, y), (x+2, y+4),
               (x-3, y+3), edge="c")
        d.face("A", (x-3, y), (x-2, y-2), (x+1, y-2), (x+2, y), (x-1, y+1), edge="")
        d.line("Y", (x-2, y), (x-1, y-2), (x, y-2))
        d.line("W", (x+2, y+1), (x+1, y+2))

    if load >= 1:
        rock(9, 9+left)
    if load >= 2:
        rock(17, 9+right)
    if load == 3:
        rock(13, 5)
    d.face("D", (1, 10+left), (20, 10+right), (18, 19+right), (4, 19+left))
    d.face("S", (20, 10+right), (24, 6+right), (22, 16+right), (18, 19+right))
    d.line("m", (20, 12+right), (23, 9+right))
    d.line("S", (4, 13+left), (18, 13+right))
    d.line("O", (4, 17+left), (18, 17+right))
    d.line("W", (4, 16+left), (18, 16+right))
    for x, dy in ((5, left), (17, right)):
        d.line("b", (x, 12+dy), (x, 17+dy))
        d.rows[13+dy][x] = "g"
        d.rows[17+dy][x] = "B"
    d.line("O", (1, 10+left), (20, 10+right), (24, 6+right))
    d.line("H", (2, 11+left), (19, 11+right))
    d.line("w", (4, 18+left), (18, 18+right))
    d.face("b", (9, 14), (11, 12), (13, 14), (11, 16))
    d.rows[14][11] = "g"

    for x, y in ((6, 21+left), (17, 21+right)):
        d.face("S", (x-2, y-1), (x-1, y-2), (x+1, y-2), (x+2, y-1),
               (x+2, y+1), (x+1, y+2), (x-1, y+2), (x-2, y+1))
        dx, dy = ((1, 0), (1, 1), (0, 1), (-1, 1))[phase]
        d.line("l", (x-dx, y-dy), (x+dx, y+dy))
        d.rows[y][x] = "g"
    return d.rows


def atlas():
    return [sum(row, []) for slope in range(5) for load in range(4)
            for row in zip(*(cart(slope, load, phase) for phase in range(4)))]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    pixels = atlas()
    if args.check:
        from export_pack_graphics import read_png
        if not OUTPUT.exists() or read_png(OUTPUT) != read_png(png_bytes(pixels, palette=COLORS)):
            parser.error(f"{OUTPUT} differs from the cart drawings")
    else:
        OUTPUT.write_bytes(png_bytes(pixels, palette=COLORS))
