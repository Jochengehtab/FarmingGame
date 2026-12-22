#!/usr/bin/env python3
"""Draw the dark hero's seven thorn-vine effect frames on a 48px grid."""
import argparse
from pathlib import Path

from draw_building_sprites import Drawing
from pixel_png import png_bytes

SIZE = 48
OUTPUT = Path(__file__).resolve().parents[1] / 'assets' / 'marshal_vines.png'
PALETTE = {
    '.': (0, 0, 0, 0), 'O': (18, 15, 25, 255), 'D': (41, 47, 35, 255),
    'g': (63, 94, 44, 255), 'G': (112, 147, 63, 255), 'l': (166, 192, 89, 255),
    'p': (109, 43, 82, 255), 'P': (202, 73, 125, 255), 's': (244, 154, 171, 255),
}
# Ground roots, reach, curl, strike, held curl, and disappearing tips.
POSES = (
    (((9,36),(12,34)), ((24,38),(24,35)), ((38,36),(35,34))),
    (((9,36),(11,32),(13,30)), ((24,38),(23,33),(24,30)), ((38,36),(36,32),(34,29))),
    (((9,36),(7,30),(10,24),(15,22)), ((24,38),(22,32),(25,26),(24,22)), ((38,36),(41,30),(37,23),(33,20))),
    (((9,36),(7,28),(12,20),(11,14),(17,11)), ((24,38),(20,31),(24,24),(23,17),(25,12)), ((38,36),(42,28),(36,20),(37,13),(31,9))),
    (((9,36),(7,27),(13,19),(11,12),(17,6),(23,8)), ((24,38),(19,30),(26,23),(22,15),(25,8),(21,4)), ((38,36),(42,29),(35,21),(37,12),(32,5),(26,9))),
    (((9,36),(8,29),(14,22),(15,17),(21,16)), ((24,38),(20,32),(25,25),(24,19)), ((38,36),(41,29),(35,22),(33,16),(29,15))),
    (((9,36),(10,32),(14,31)), ((24,38),(22,34),(25,32)), ((38,36),(37,32),(34,30))),
)


def vine(drawing, points, index):
    if len(points) < 2:
        return
    # The dark outline and offset highlight use whole pixels. Each elbow has
    # a triangular thorn, with the brightest point on the moving tip.
    drawing.line('O', *((x-1, y) for x,y in points))
    drawing.line('O', *((x+1, y) for x,y in points))
    drawing.line('O', *((x, y+1) for x,y in points))
    drawing.line('D', *points)
    drawing.line('g', *((x, y-1) for x,y in points))
    for i,(x,y) in enumerate(points[1:-1],1):
        side = -1 if (i+index)%2 else 1
        drawing.face('p',(x,y),(x+side*3,y-2),(x+side,y+1),edge='O')
        drawing.line('G',(x,y-1),(x+side,y-2))
    x,y=points[-1]
    drawing.face('P',(x-1,y+1),(x,y-2),(x+2,y),(x,y+1),edge='p')
    drawing.line('s',(x,y-1),(x,y))


def frame(index):
    d=Drawing(SIZE,SIZE)
    # The broken violet circle marks the position before the roots emerge.
    for color,points in (
        ('p',((8,34),(13,31),(18,30))),('p',((29,30),(35,31),(39,34))),
        ('P',((8,37),(14,39),(19,40))),('P',((29,40),(35,39),(40,37))),
        ('p',((4,35),(7,36))),('p',((41,35),(44,35))),
    ):
        d.line(color,*points)
    for column,points in enumerate(POSES[index]):
        vine(d,points,column)
    return d.rows


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check',action='store_true')
    args=parser.parse_args()
    sheet=[[] for _ in range(SIZE)]
    for i in range(len(POSES)):
        for dest,row in zip(sheet,frame(i)):
            dest.extend(row)
    from export_pack_graphics import draft_asset, read_png
    data = draft_asset("marshal_vines.png")
    if args.check:
        if read_png(OUTPUT) != read_png(data):
            parser.error('Vine atlas differs from the original pixel drawing')
    else:
        OUTPUT.write_bytes(data)


if __name__=='__main__':
    main()
