#!/usr/bin/env python3
"""Ore cart on a pixel grid. The last row holds the independently rolling wheels."""

import argparse
from pathlib import Path

from draw_building_sprites import Drawing, PALETTE
from pixel_png import png_bytes

OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "mine_cart.png"
SIZE, COLUMNS = 32, 8
X, Y = 16, 23  # contact with the rail, also used by MineRail
COLORS = {**PALETTE, "a": (220, 124, 39, 255), "A": (255, 191, 68, 255),
          "Y": (255, 246, 177, 255), "c": (100, 55, 34, 255),
          "i": (132, 165, 187, 255), "I": (208, 235, 238, 255)}

# Side and leading corner of the rim, from broadside to end-on. Opposite
# corners share the same centre. Keep the tub upright even on a steep bend.
RIM = (
    (-10, 4, 10, 4), (-11, 3,  9, 5), (-12, 2,  7, 6), (-12, 1,  6, 6),
    (-12, 0,  4, 7), (-12,-1,  3, 7), (-12,-2,  1, 7), (-12,-2,  0, 7),
    (-11,-3, -1, 7), (-11,-4, -2, 7), (-10,-4, -3, 7), (-10,-4, -4, 7),
    ( -9,-5, -4, 7), ( -9,-5, -5, 7), ( -8,-5, -6, 6), ( -8,-6, -6, 6),
    ( -7,-6, -7, 6),
)


def cart(view, load, level=1):
    d = Drawing(SIZE, SIZE)
    x, y, u, v = RIM[min(view, 32-view)]
    if view > 16:
        x, u = -x, -u
    corners = ((x, y), (u, v), (-x, -y), (-u, -v))
    metal, glint = (("b", "H"), ("i", "I"), ("a", "A"))[level-1]

    def point(i, height, scale=1):
        a, b = corners[i]
        return X+round(a*scale), Y+round(b*scale)-height

    # Undercarriage above the wheels, then the open rim and its dark interior.
    d.face("O", *(point(i, 5, .67) for i in range(4)))
    d.face("S", *(point(i, 14) for i in range(4)))
    d.face("O", *(point(i, 14, .78) for i in range(4)))
    d.face("D", *(point(i, 13, .50) for i in range(4)), edge="")
    for i, j in ((0, 3), (3, 2)):
        if abs(corners[i][0]-corners[j][0]) > 1:
            d.line("l" if level==1 else glint, point(i, 15), point(j, 15))

    def rock(x, y):
        d.face("a", (x-4, y+1), (x-2, y-3), (x+2, y-3), (x+4, y), (x+2, y+4),
               (x-3, y+3), edge="c")
        d.face("A", (x-3, y), (x-2, y-2), (x+1, y-2), (x+2, y), (x-1, y+1), edge="")
        d.line("Y", (x-2, y), (x-1, y-2), (x, y-2))
        d.line("W", (x+2, y+1), (x+1, y+2))

    # Seat the lower rocks against the near wall. Their relative heights
    # follow the long side of the tub through both diagonals.
    tilt = round((v*v-y*y)/24) * (1 if view <= 16 else -1)
    if load >= 1:
        rock(X-3, Y-12-tilt)
    if load >= 2:
        rock(X+3, Y-12+tilt)
    if load == 3:
        rock(X, Y-17)
        d.line("a", (X-2, Y-10), (X+2, Y-10))

    for i in (0, 1):
        a, b = point(i, 14), point(i+1, 14)
        c, e = point(i, 5, .76), point(i+1, 5, .76)
        width = abs(a[0]-b[0])
        if not width:
            continue
        d.face("D" if i == 0 else "S", a, b, e, c)
        d.line("W", point(i, 7, .82), point(i+1, 7, .82))
        d.line("w", point(i, 6, .79), point(i+1, 6, .79))
        d.line("O", c, e)
        if level>1:
            d.line(metal, point(i, 6, .79), point(i+1, 6, .79))
            if level==3:
                d.line("R", point(i, 9, .88), point(i+1, 9, .88))
        if width >= 6:
            def brace(t, p, q):
                return tuple(round(left+(right-left)*t) for left, right in zip(p, q))

            for t in (.2, .8):
                top, bottom = brace(t, a, b), brace(t, c, e)
                if level>1:
                    d.line("O", (top[0]+1, top[1]+2), (bottom[0]+1, bottom[1]-1))
                d.line(metal, (top[0], top[1]+2), (bottom[0], bottom[1]-1))
                d.rows[top[1]+3][top[0]] = "g" if level==1 else glint
        if width >= 10:
            mx, my = (a[0]+b[0])//2, (a[1]+b[1])//2+4
            d.face(metal, (mx-2, my), (mx, my-2), (mx+2, my), (mx, my+2))
            d.rows[my][mx] = ("g", "I", "T")[level-1]
    if level>1:
        # Reinforced corner posts extend above the lip on both sides.
        for i in range(3):
            x0, y0 = point(i, 14)
            d.face(metal, (x0-1,y0-2), (x0+1,y0-2), (x0+1,y0+3), (x0-1,y0+3))
            d.rows[y0-1][x0] = glint
            if level==3:
                d.line("A", (x0-1,y0-1), (x0+1,y0-1))
                d.rows[y0][x0] = "Y"
    d.line("O", *(point(i, 14) for i in range(3)))
    for i in (0, 1):
        # A vanishing end wall must not flash a full-height white line.
        width = abs(corners[i][0]-corners[i+1][0])
        if width:
            d.line(glint if width >= 4 else "m", point(i, 13), point(i+1, 13))
    return d.rows


def wheel(view):
    d = Drawing(SIZE, SIZE)
    x, y = X, Y-2
    if view < 4:
        d.face("m", (x-2, y-1), (x-1, y-2), (x+1, y-2), (x+2, y-1),
               (x+2, y+1), (x+1, y+2), (x-1, y+2), (x-2, y+1))
        dx, dy = ((1, 0), (1, 1), (0, 1), (-1, 1))[view]
        d.line("l", (x-dx, y-dy), (x+dx, y+dy))
        d.rows[y][x] = "g"
    else:
        d.face("m", (x-1, y-2), (x+1, y-2), (x+1, y+2), (x-1, y+2))
        d.rows[y-1+view%4][x] = "B"
    return d.rows


def atlas(level=1):
    cells = [cart(view, load, level) for load in range(4) for view in range(32)]
    cells.extend(wheel(view) for view in range(COLUMNS))
    return [sum(row, []) for start in range(0, len(cells), COLUMNS)
            for row in zip(*cells[start:start+COLUMNS])]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for level in (1, 2, 3):
        target = OUTPUT if level==1 else OUTPUT.with_name(f"mine_cart_{level}.png")
        data = png_bytes(atlas(level), palette=COLORS)
        if args.check:
            from export_pack_graphics import read_png
            if not target.exists() or read_png(target) != read_png(data):
                parser.error(f"{target} differs from the cart drawings")
        else:
            target.write_bytes(data)
