#!/usr/bin/env python3
"""Hand-drawn growth poses over the original flower hero's land and swim frames."""
import argparse
from pathlib import Path

from draw_building_sprites import Drawing
from export_original_characters import load_project, poses_for, png_content
from pixel_png import png_bytes

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "assets" / "hero_growth.png"
WIDTH, HEIGHT, GROUND = 96, 88, 80
COLUMNS, PHASES = 32, 8
ORGANIC = {
    ".": (0, 0, 0, 0),
    **{k: (*bytes.fromhex(v), 255) for k,v in {
        "o": "154322", "d": "24672c", "g": "45a83c", "l": "91d65b",
        "h": "d4f28c", "r": "4b3023", "b": "8b5a37", "t": "d09c64",
        "p": "a33c72", "P": "ee7eaa", "w": "ffe0ee", "W": "fff9df",
        "v": "7463ba", "V": "b9a2ef", "y": "e9ad37", "Y": "fff075",
    }.items()},
}

# Growth, open bloom, sway, then retract. Offset each plant along the cycle.
GROWTH = (0, 1, 2, 3, 4, 3, 2, 1)

# Hand-plotted paths relative to each attachment point.
GRASS = (
    (((0,0),(-1,-2)), ((0,0),(1,-2)), ((0,0),(2,-1))),
    (((0,0),(-2,-3),(-4,-4)), ((0,0),(0,-5),(1,-6)), ((0,0),(3,-3),(5,-4))),
    (((0,0),(-2,-4),(-5,-6)), ((0,0),(0,-6),(-1,-9)), ((1,0),(4,-4),(6,-6))),
    (((0,0),(-2,-5),(-6,-7)), ((0,0),(-1,-6),(-2,-11)), ((1,0),(4,-5),(7,-7))),
    (((0,0),(-3,-4),(-7,-6)), ((0,0),(-2,-7),(-4,-10)), ((1,0),(3,-5),(6,-8))),
)
STEMS = (
    ((0,0),(0,-2)),
    ((0,0),(-1,-3),(-2,-5)),
    ((0,0),(-1,-4),(-3,-7),(-3,-9)),
    ((0,0),(-1,-4),(-3,-8),(-4,-12)),
    ((0,0),(-2,-5),(-4,-8),(-6,-11)),
)
ROOTS = (
    (((0,0),(0,3)), ((0,2),(-2,3))),
    (((0,0),(-1,4),(1,7)), ((-1,4),(-4,6))),
    (((0,0),(-1,4),(2,8),(1,11)), ((1,7),(-3,9),(-4,12))),
    (((0,0),(-1,4),(2,8),(0,12),(3,16)),
     ((1,7),(-3,9),(-5,12),(-7,13)), ((0,12),(-2,15))),
    (((0,0),(-2,4),(1,8),(-1,12),(1,16)),
     ((1,8),(-4,9),(-6,13),(-8,14)), ((-1,12),(-4,15))),
)

# x, y (at twice the original pixel density, relative to the head), mirrored motif,
# cycle offset. The face remains open; the back supports an additional climbing stem.
FRONT = {
    "grass": ((17,32,False,0),(24,28,False,3),(44,29,True,1),(50,33,True,5),(21,43,False,6)),
    "flowers": ((19,32,False,2,"P"),(47,32,True,5,"W"),(42,45,True,0,"V")),
    "roots": ((19,38,False,3),(46,39,True,6),(29,46,True,1)),
    "body_flowers": ((27,54,False,1,"W"),(35,55,True,5,"P")),
}
SIDE = {
    "grass": ((16,32,False,0),(23,29,False,3),(39,29,True,5),(44,32,True,1),(20,40,False,6)),
    "flowers": ((18,32,False,2,"W"),(41,30,True,5,"P"),(40,44,True,0,"V")),
    "roots": ((19,38,False,3),(42,36,True,6),(33,46,False,1)),
    "body_flowers": ((31,54,False,1,"W"),(40,54,True,5,"P")),
}
REAR_SIDE = {
    "grass": ((13,32,False,0),(20,29,False,3),(42,28,True,5),(45,32,True,1),(31,39,False,6)),
    "flowers": ((16,32,False,2,"W"),(42,29,True,5,"P"),(31,40,True,0,"V")),
    "roots": ((16,37,False,3),(41,37,True,6),(29,44,False,1),(35,33,True,4)),
    "body_flowers": ((28,55,False,1,"W"),(37,54,True,5,"P")),
}
REAR = {
    "grass": ((17,32,False,0),(24,28,False,3),(44,29,True,1),(50,33,True,5),(33,38,False,6)),
    "flowers": ((19,32,False,2,"P"),(47,32,True,5,"W"),(34,40,True,0,"V")),
    "roots": ((19,37,False,3),(46,37,True,6),(30,45,True,1),(36,33,False,4)),
    "body_flowers": ((27,54,False,1,"W"),(39,55,True,5,"P")),
}
DIRECTIONS = (FRONT, SIDE, SIDE, REAR_SIDE, REAR)
SPIN = ((0,False),(1,False),(3,False),(4,False),(4,True),(1,True))


def points_at(points, x, y, flip):
    return tuple((x + (-px if flip else px), y + py) for px,py in points)


def leaf(d, x, y, flip, light="l"):
    shape = points_at(((0,0),(-3,-1),(-4,-4),(-1,-3)),x,y,flip)
    d.face("g",*shape,edge="d")
    d.line(light,*points_at(((-3,-3),(-1,-1)),x,y,flip))


def grass(d, x, y, flip, stage):
    for i,branch in enumerate(GRASS[stage]):
        path = points_at(branch,x,y,flip)
        d.line("o",*path)
        d.line("d",*((px+(-1 if flip else 1),py) for px,py in path))
        d.line("l" if i==1 else "g",*path)
        d.line("h",path[-1],path[-1])


def flower(d, x, y, flip, stage, petal):
    path = points_at(STEMS[stage],x,y,flip)
    d.line("o",*((px+(-1 if flip else 1),py) for px,py in path))
    d.line("g",*path)
    if stage >= 2:
        leaf(d,*path[1],flip)
    cx,cy=path[-1]
    if stage <= 1:
        d.line("d",(cx,cy),(cx,cy-1))
        d.line(petal,(cx,cy-2),(cx,cy-1))
    elif stage == 2:
        d.face(petal,(cx-1,cy),(cx-2,cy-2),(cx,cy-3),(cx+2,cy-2),(cx+1,cy),edge="p" if petal=="P" else "o")
        d.line("Y",(cx,cy-2),(cx,cy-2))
    else:
        edge={"P":"p","W":"y","V":"v"}[petal]
        d.face(petal,(cx,cy-4),(cx+2,cy-3),(cx+2,cy-1),(cx+4,cy-1),
               (cx+4,cy+1),(cx+2,cy+2),(cx,cy+1),(cx-2,cy+3),
               (cx-3,cy+1),(cx-2,cy-1),(cx-4,cy-2),(cx-3,cy-4),(cx-1,cy-3),edge=edge)
        d.line("w" if petal=="P" else "W",(cx-1,cy-3),(cx,cy-2))
        d.line("Y",(cx,cy-1),(cx+1,cy))
        d.line("y",(cx,cy),(cx,cy+1))


# Tiny blossoms on the clay body grow from the same trailing roots.
BODY_STEMS = (
    ((0,0),(0,-1)),
    ((0,0),(-1,-2),(-2,-3)),
    ((0,0),(-1,-3),(-3,-5)),
    ((0,0),(-1,-3),(-3,-7)),
    ((0,0),(-2,-3),(-4,-6)),
)


def body_flower(d, x, y, flip, stage, petal):
    path=points_at(BODY_STEMS[stage],x,y,flip)
    d.line("d",*path)
    d.line("l",path[-2],path[-1])
    cx,cy=path[-1]
    if stage<2:
        d.line(petal,(cx,cy-1),(cx,cy-1))
    else:
        d.line(petal,(cx-2,cy),(cx+2,cy))
        d.line(petal,(cx,cy-2),(cx,cy+2))
        d.line("Y",(cx,cy),(cx,cy))
        d.line("W",(cx-1,cy-1),(cx-1,cy-1))


def root(d, x, y, flip, stage):
    for branch in ROOTS[stage]:
        path=points_at(branch,x,y,flip)
        d.line("r",*((px+(-1 if flip else 1),py) for px,py in path))
        d.line("b",*path)
        if stage>=2:
            d.line("t",path[-2],path[-1])
    if stage >= 2:
        leaf(d,*points_at(ROOTS[stage][0],x,y,flip)[1],not flip)


def growth(direction, phase):
    # Extra margin under the head lets the roots wrap around the clay torso.
    d=Drawing(64,68)
    plants=DIRECTIONS[direction]
    for x,y,flip,offset in plants["roots"]:
        root(d,x,y,flip,GROWTH[(phase+offset)%PHASES])
    for x,y,flip,offset in plants["grass"]:
        grass(d,x,y,flip,GROWTH[(phase+offset)%PHASES])
    for x,y,flip,offset,petal in plants["flowers"]:
        flower(d,x,y,flip,GROWTH[(phase+offset)%PHASES],petal)
    for x,y,flip,offset,petal in plants["body_flowers"]:
        body_flower(d,x,y,flip,GROWTH[(phase+offset)%PHASES],petal)
    return d.rows


def frame(base, palette, foreground, profile, row, column, phase):
    """Align the hand-plotted plants to the existing pose's blossom and arms."""
    size=64 if profile=="land" else 32
    origin_x=size//2-WIDTH//4
    origin_y=(56 if profile=="land" else 28)-GROUND//2
    # Pink cap top exactly follows the original head's compression and rise.
    pink_y=min(i//size for i,key in enumerate(base)
               if palette[key][3] and palette[key][0]>palette[key][1]+35
               and palette[key][2]>palette[key][1]+18)
    direction,mirror=SPIN[column-7] if row==5 else (row,False)
    overlay=growth(direction,phase)
    canvas=[["."]*WIDTH for _ in range(HEIGHT)]
    for y in range(HEIGHT):
        sy=origin_y+y//2
        if not 0<=sy<size:
            continue
        for x in range(WIDTH):
            sx=origin_x+x//2
            if 0<=sx<size:
                key=base[sy*size+sx]
                canvas[y][x]=key if key!="_" else "."
    offset_y=(pink_y-origin_y)*2-16
    for y,pixels in enumerate(overlay):
        dy=y+offset_y
        if not 0<=dy<GROUND:
            continue
        for x,key in enumerate(pixels):
            if key==".":
                continue
            dx=16+(63-x if mirror else x)
            sx=origin_x+dx//2
            sy=origin_y+dy//2
            if 0<=sx<size and 0<=sy<size:
                # Keep the original swinging hands and weapons in front.
                if foreground[sy*size+sx]!="_":
                    continue
                # Preserve the swimming body's contact silhouette at the shore.
                if profile=="swim" and sy>=18 and base[sy*size+sx]=="_":
                    continue
            canvas[dy][dx]=key
    return canvas


def load_frames(profile):
    state=load_project(ROOT/"art"/"characters"/f"hero-{profile}.sqlite3.gz")
    frames,palette,_=poses_for(state,"hero",profile)
    foreground={(item["row"],item["column"]):item["pixels"]["foreground"]
                for item in state["frames"].values()}
    return frames,palette,foreground


def build():
    # Land has 78 slots (including blank spin slots), swimming another 35.
    slots=6*13+5*7
    rows=(slots*PHASES+COLUMNS-1)//COLUMNS
    sheet=[["."]*(COLUMNS*WIDTH) for _ in range(rows*HEIGHT)]
    colors=dict(ORGANIC)
    for profile in ("land","swim"):
        frames,palette,foreground=load_frames(profile)
        colors.update(palette)
        for (row,column),base in frames.items():
            slot=row*13+column if profile=="land" else 78+row*7+column
            for phase in range(PHASES):
                index=slot*PHASES+phase
                x,y=index%COLUMNS*WIDTH,index//COLUMNS*HEIGHT
                pose=frame(base,palette,foreground[row,column],profile,row,column,phase)
                for j,line in enumerate(pose):
                    sheet[y+j][x:x+WIDTH]=line
    return png_bytes(sheet,palette=colors)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check",action="store_true")
    args=parser.parse_args()
    from export_pack_graphics import draft_asset, read_png
    data = draft_asset("hero_growth.png")
    if args.check:
        if read_png(OUTPUT) != read_png(data):
            parser.error("Hero growth atlas differs from the original pixel drawings")
    else:
        OUTPUT.write_bytes(data)
