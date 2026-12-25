#!/usr/bin/env python3
"""Check the pixelart MCP exports against the game's sprite atlas layouts."""
import argparse
import re
from dataclasses import dataclass

from export_pack_graphics import ASSETS, ROOT, ROLES, extract, read_png

MACHINES = ('brummfels', 'bee', 'dragonfly')
FIXED = ('flower', 'camp', 'friends', 'swim')
SHEETS = (*FIXED, *ROLES, 'rose', 'eclipse', *MACHINES)
# Keep in step with FigureAnimations::Texture. Trimmed poses need headroom
# for helmets and exhausts, but feet and the pivot of every clip stay put.
SIDE, ABOVE = 6, 8


@dataclass(frozen=True)
class Cell:
    role: str
    direction: int
    clip: int
    frame: int
    x: int
    y: int
    w: int
    h: int
    px: int
    py: int


def cells(sheet):
    if sheet in FIXED:
        if sheet == 'swim':
            for i, role in enumerate(ROLES):
                for d in range(5):
                    for f in range(7):
                        yield Cell(role, d, i*5+d, f, f*32, (i*5+d)*32, 32, 32, 16, 28)
        elif sheet == 'friends':
            for i, role in enumerate(ROLES[:5]):
                for f in range(12):
                    yield Cell(role, 2, i, f, f*64, i*64, 64, 64, 32, 56)
        else:
            for i, role in enumerate(ROLES[:1] if sheet == 'flower' else ROLES[1:]):
                for d in range(6):
                    for f in range(13):
                        yield Cell(role, d, i*6+d, f, (i//4*13+f)*64, (i%4*6+d)*64, 64, 64, 32, 56)
        return
    header = (ROOT / 'src/engine/view/roster_timing.h').read_text(encoding='utf-8')
    counts = {name: 1 + ends.count(',') for name, ends in re.findall(r'int (timing\d+)\[\]\{([^}]+)', header)}
    section = header.split(' '+sheet+'{"assets/roster_', 1)[1].split('}}};', 1)[0]
    role = {'rose': 'hero', 'eclipse': 'marshal'}.get(sheet, sheet)
    for i, line in enumerate(section.splitlines()[1:]):
        fields = line.strip().strip('{},').split(', ')
        top, cols, w, h, px, py = map(int, fields[:6])
        d = 0 if role in MACHINES else i//(2 if sheet in ('rose', 'eclipse') else 8)
        for f in range(counts[fields[6]]):
            yield Cell(role, d, i, f, (f%cols)*w, top+(f//cols)*h, w, h, px, py)


def atlas(name, size=None):
    image = read_png(ASSETS / f"{name}.png")
    if size and image[:2] != size:
        raise ValueError(f"{name} has size {image[:2]}, expected {size}")
    return image


def check_distinct(label, views):
    sprites = [b"".join(rows) for rows in views]
    if not all(any(s[3::4]) for s in sprites):
        raise ValueError(f"Missing art for {label}")
    if len(set(sprites)) != len(sprites):
        raise ValueError(f"Repeated level for {label}")


def roster(sheet):
    base = atlas("roster_" + sheet)
    layout = list(cells(sheet))
    side, above = (0, 0) if sheet in FIXED else (SIDE, ABOVE)
    width = max((c.x//c.w+1)*(c.w+2*side) for c in layout) if side else base[0]
    height = base[1]+above*len({c.y for c in layout})
    levels = [atlas(f"roster_{sheet}_{rank}", (width, height)) for rank in (1, 2, 3)]
    previous, row = None, -1
    for c in layout:
        if c.y != previous:
            previous, row = c.y, row+1
        original = extract(base, c.x, c.y, c.w, c.h)
        x, y = c.x + 2*side*(c.x//c.w), c.y + above*row
        variants = [extract(image, x, y, c.w+side*2, c.h+above) for image in levels]
        if not any(b"".join(original)[3::4]):
            if any(any(b"".join(rows)[3::4]) for rows in variants):
                raise ValueError(f"Unexpected art in unused slot {sheet} {c}")
            continue
        padding = bytes(4*side)
        padded = [bytes(4*(c.w+2*side))]*above + [padding+r+padding for r in original]
        check_distinct(f"{sheet} {c}", [padded, *variants])


def bee_shots():
    # At full recoil the lens touches the projectile cut. Test the same small
    # region relative to both pivots, independent of atlas packing and padding.
    for sheet, first in (("bee", 6), ("volley", 2)):
        image = atlas("roster_" + sheet)
        for c in cells(sheet):
            if c.clip == first and 36 <= c.frame <= 40:
                region = (18, -6, 2, 14)
            elif c.clip == first+1 and c.frame == 23:
                region = (13, -8, 1, 7)
            else:
                continue
            x, y, w, h = region
            pixels = extract(image, c.x+c.px+x, c.y+c.py+y, w, h)
            if any(b"".join(pixels)[3::4]) != (sheet == "bee"):
                raise ValueError(f"Bee lens must stay with its owner in {sheet} {c}")


def village():
    walls = atlas("village_walls", (224, 126))
    check_distinct("wall levels and ruin", [extract(walls, i % 7 * 32, i // 7 * 42, 32, 42)
                                            for i in range(21)])
    pins = atlas("tactical_pins", (84, 12))
    check_distinct("map symbols", [extract(pins, i * 12, 0, 12, 12) for i in range(7)])
    for story in ("escape", "awakening", "pardon"):
        previous, openings = None, []
        for page in range(10):
            sheet = atlas(f"village_{story}_{page}", (1920, 1200))
            for cell in range(20):
                frame = extract(sheet, cell % 4 * 480, cell // 4 * 240, 480, 240)
                if cell == 0 and page % 2 == 0:
                    openings.append(frame)
                if b"".join(frame)[3::4].count(255) != 480 * 240:
                    raise ValueError(f"Uncovered pixels in {story} page {page} cell {cell}")
                if previous == frame:
                    raise ValueError(f"Repeated frame in {story} page {page} cell {cell}")
                previous = frame
        check_distinct(f"opening frames of each shot in {story}", openings)
    buildings = atlas("village_motion", (1920, 1664))
    offsets = (0, 60, 108, 156, 192)
    for kind, (w, h) in enumerate(((58, 52), (46, 38), (46, 36), (36, 46))):
        for enemy in (0, 1):
            views = []
            for rank in range(20):
                for frame in range(8):
                    x = 384*(rank%5) + 192*(frame%2) + offsets[kind]
                    y = 416*(rank//5) + 104*(frame//2) + 52*enemy
                    tile = extract(buildings, x, y, offsets[kind+1]-offsets[kind], 52)
                    if any(any(line[(w if j<h else 0)*4+3::4]) for j, line in enumerate(tile)):
                        raise ValueError(f"Building outside renderer bounds at {x},{y}")
                    views.append(extract(buildings, x, y, w, h))
            check_distinct(f"building {kind} side {enemy}", views)
    posts = atlas("village_posts", (256, 1920))
    check_distinct("trade buildings", [extract(posts, 32*f, 32*row, 32, 32)
                                       for row in range(60) for f in range(8)])
    for name, size, columns, count in (("village_trade", (384, 108), 12, 36),
                                       ("mine_cart", (256, 544), 8, 136)):
        levels = 20 if name == "mine_cart" else 3
        images = [atlas(f"{name}_{level}", size) for level in range(1, levels+1)]
        for i in range(count):
            check_distinct(f"{name} frame {i}",
                           [extract(image, i%columns*32, i//columns*32, 32, 32) for image in images])
        if name == "mine_cart":
            for level, image in enumerate(images, 1):
                for view in range(32):
                    check_distinct(f"cart {level} view {view}",
                                   [extract(image, view%8*32, (view//8+4*load)*32, 32, 32) for load in range(4)])
        if name == "village_trade":
            for i in range(4):
                check_distinct(f"cargo {i}", [extract(image, i*12, 96, 12, 12) for image in images])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("group", choices=("village", "roster"))
    if parser.parse_args().group == "village":
        village()
    else:
        bee_shots()
        for name in SHEETS:
            roster(name)
