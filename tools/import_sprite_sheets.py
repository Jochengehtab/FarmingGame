#!/usr/bin/env python3
"""Extract the original directional animation frames into the runtime atlases."""

import argparse
import json
from pathlib import Path
from statistics import median
from struct import iter_unpack

from PIL import Image

TOOLS = Path(__file__).resolve().parent
SOURCES = TOOLS / "sprite_sheets"
ASSETS = TOOLS.parent / "assets"
CELL = 64
FOOT = 56
HERO = 9
COLUMNS = 13
ROWS = 6
UNITS_PER_BLOCK = 4
# Atlas rows ordered by allied worker, Blade, Shield, Spark, guard, archer, enemy worker, marshal.
CAMP = (4, 8, 12, 7, 3, 2, 1, 6)


def pack(atlas, number, poses, unit):
    with Image.open(SOURCES / f"{number}.png") as image:
        sheet = image.convert("RGBA")
    background = sheet.getpixel((0, 0))
    markers = {(240, 248, 0, 255)}
    if number == HERO:
        markers.add((247, 255, 0, 255))
    clean = sheet.copy()
    alpha = Image.new("L", sheet.size)
    alpha.putdata([0 if pixel == background or pixel in markers else pixel[3]
                   for pixel in iter_unpack("BBBB", sheet.tobytes())])
    clean.putalpha(alpha)
    column_offset = unit // UNITS_PER_BLOCK * COLUMNS
    row_offset = unit % UNITS_PER_BLOCK * ROWS

    def place(box, column, row):
        left, top, right, bottom = box
        sprite = clean.crop(box)
        visible = sprite.getbbox()
        if visible is None:
            raise ValueError(f"Empty source frame in sheet {number}: {box}")
        sprite = sprite.crop(visible)
        left += visible[0]
        ground = [x for y in range(max(top, bottom - 5), bottom + 5)
                  for x in range(max(left - 4, 0), min(right + 4, sheet.width))
                  if sheet.getpixel((x, y)) in markers]
        center = round(median(ground)) - left if ground else sprite.width // 2
        x = min(CELL - sprite.width, max(0, CELL // 2 - center))
        if x < 0 or sprite.height > FOOT:
            raise ValueError(f"Source frame does not fit in a cell in sheet {number}: {box}")
        atlas.paste(sprite, ((column_offset + column) * CELL + x,
                             (row_offset + row) * CELL + FOOT - sprite.height), sprite)

    if len(poses["walk"]) != 5 or len(poses["attack"]) != 5:
        raise ValueError(f"Expected five directions in sheet {number}")
    for direction, (walk, attack) in enumerate(zip(poses["walk"], poses["attack"], strict=True)):
        if len(walk) != 7 or len(attack) != 6:
            raise ValueError(f"Incomplete sequence in sheet {number}, direction {direction}")
        for column, box in enumerate(walk + attack):
            place(box, column, direction)
    spin = poses.get("spin", [])
    if spin and len(spin) != 6:
        raise ValueError(f"Incomplete spin sequence in sheet {number}")
    for column, box in enumerate(spin, start=7):
        place(box, column, 5)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Check that the game atlases match the supplied sheets")
    args = parser.parse_args()
    layouts = json.loads((SOURCES / "frames.json").read_text())
    for name, numbers in (("hero_sprites.png", (HERO,)), ("camp_unit_sprites.png", CAMP)):
        blocks = (len(numbers) + UNITS_PER_BLOCK - 1) // UNITS_PER_BLOCK
        atlas = Image.new("RGBA", (blocks * COLUMNS * CELL, min(len(numbers), UNITS_PER_BLOCK) * ROWS * CELL))
        for index, number in enumerate(numbers):
            pack(atlas, number, layouts[str(number)], index)
        path = ASSETS / name
        if args.check:
            with Image.open(path) as installed:
                if installed.mode != atlas.mode or installed.size != atlas.size or installed.tobytes() != atlas.tobytes():
                    parser.error(f"{path} differs from the supplied sheets")
        else:
            atlas.save(path)


if __name__ == "__main__":
    main()
