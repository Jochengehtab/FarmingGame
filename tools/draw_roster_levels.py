#!/usr/bin/env python3
"""Fit hand-pixelled equipment to each of the game's original animation cels."""
import argparse
import re
from dataclasses import dataclass

from export_pack_graphics import ASSETS, ROOT, ROLES, read_png, rgba_png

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


def read_cell(rows, cell):
    x0 = 4*cell.x
    return {(x//4-cell.px, y-cell.py): row[x0+x:x0+x+3].hex()
            for y, row in enumerate(rows[cell.y:cell.y+cell.h])
            for x in range(0, cell.w*4, 4) if row[x0+x+3]}


def frames(sheet):
    rows = read_png(ASSETS / f'roster_{sheet}.png')[2]
    for c in cells(sheet):
        pixels = read_cell(rows, c)
        if pixels:
            yield c.role, pixels, c.direction, c.clip, c.frame


def upgraded(sheet, check):
    if sheet in MACHINES:
        from level_machines import dress
    else:
        from level_costumes import dress
    w, h, original = read_png(ASSETS / f'roster_{sheet}.png')
    layout = list(cells(sheet))
    side, above = (0, 0) if sheet in FIXED else (SIDE, ABOVE)
    if side:
        width = max((c.x//c.w+1)*(c.w+2*side) for c in layout)
        height = h+above*len({c.y for c in layout})
    else:
        width, height = w, h
    if max(width, height)>4096:
        raise ValueError(f'Texture exceeds supported dimensions: {sheet}')
    ranks = (2, 3)
    images = {rank: ([bytearray(4*width) for _ in range(height)] if side else list(map(bytearray, original)))
              for rank in ranks}
    palette = {}
    row_index, last_y, count = -1, -1, 0
    for c in layout:
        if c.y != last_y:
            row_index += 1
            last_y = c.y
        before = read_cell(original, c)
        if not before:
            continue
        count += 1
        left = c.x + 2*side*(c.x//c.w)
        top = c.y + above*row_index
        px, py = c.px+side, c.py+above
        previous = before
        for rank in ranks:
            changed = before.copy()
            dress(c.role, changed, rank, c.direction, sheet, c.clip, c.frame)
            if changed == before or changed == previous:
                raise ValueError(f'No new drawing for {c} at level {rank}')
            previous = changed
            image = images[rank]
            if not side:
                for x,y in before.keys()-changed.keys():
                    start = 4*(left+px+x)
                    image[top+py+y][start:start+4] = bytes(4)
            for (x,y), color in changed.items():
                if not 0<=px+x<c.w+2*side or not 0<=py+y<c.h+above:
                    raise ValueError(f'Outside cel {c}, rank {rank}: {x},{y}')
                if color not in palette:
                    palette[color] = bytes.fromhex(color+'ff')
                    if len(palette[color]) != 4:
                        raise ValueError(f'Invalid colour {color}')
                start = 4*(left+px+x)
                image[top+py+y][start:start+4] = palette[color]
    for rank, rows in images.items():
        path = ASSETS / f'roster_{sheet}_{rank}.png'
        if check:
            if not path.exists() or read_png(path) != (width, height, rows):
                raise ValueError(f'Stale sprite sheet: {path}')
        else:
            path.write_bytes(rgba_png(rows))
    print(sheet, count, 'poses per level', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--sheet', choices=SHEETS, action='append')
    options = parser.parse_args()
    for name in options.sheet or SHEETS:
        upgraded(name, options.check)
