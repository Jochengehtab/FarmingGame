#!/usr/bin/env python3
"""Pixel heart, inlaid gauge and brass end cap for the battle HUD."""

import argparse
from pathlib import Path

from pixel_png import png_bytes

OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "health_bars.png"

# Each nine-pixel row of the atlas is one faction. The three single-column
# strips between the heart and finial are stretched by Atlas::drawHealth.
HEART = (
    ".###.###..",
    "#llh#hhm##",
    "#wlhhhmm#g",
    "#hhmmmms##",
    "#mmmmmss##",
    ".#mmmss#g#",
    "..#mss#gb#",
    "...#s##bbd",
    "....#..###",
)
CAP = (
    "....",
    "##..",
    "gg#.",
    "#bg#",
    "#bw#",
    "#gb#",
    "#b#.",
    "dd#.",
    "##..",
)
EMPTY = ".#bDTTTd#"
FULL = ".#ghmmsd#"
DIVIDER = ".#b#DDDd#"
# At distant zoom only the outlines and the two-tone fill remain.
SMALL = ("####.....", "#DT#.....", "#hm#.....")

FRAME = {"#": "191828", "D": "252338", "T": "463851", "d": "624036",
         "b": "ae7245", "g": "f1b85e", "w": "fff1b5"}
# Glint, highlight, face, shadow. Order matches StrategySprites::HealthTone.
TONES = (
    ("ecffd5", "a6f6b2", "4ed596", "218474"),
    ("fff1c8", "ffaa8c", "f65d62", "a32b4e"),
    ("fff6cd", "ffea93", "fbd76d", "d47933"),
)


def atlas():
    pixels = []
    for tone in TONES:
        colors = {**FRAME, **dict(zip("lhms", tone))}
        for parts in zip(HEART, EMPTY, FULL, DIVIDER, CAP, *SMALL):
            pixels.append(["." if key == "." else colors[key] for key in "".join(parts)])
    palette = {key: (*bytes.fromhex(key), 255) for row in pixels for key in row if key != "."}
    return png_bytes(pixels, palette={**palette, ".": (0, 0, 0, 0)})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = atlas()
    if args.check:
        from export_pack_graphics import read_png
        if not OUTPUT.exists() or read_png(OUTPUT) != read_png(data):
            parser.error(f"{OUTPUT} differs from the health bar drawings")
    else:
        OUTPUT.write_bytes(data)
