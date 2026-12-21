#!/usr/bin/env python3
"""Hand-plotted flying bee, wing poses and interchangeable electric arcs."""
import argparse
from pathlib import Path

from draw_building_sprites import Drawing
from pixel_png import png_bytes

WIDTH, HEIGHT = 48, 40
OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "electric_bee.png"
PALETTE = {
    ".": (0, 0, 0, 0),
    **{key: (*bytes.fromhex(rgb), 255) for key, rgb in {
        "O": "252331", "D": "413747", "S": "625365", "b": "a85d32",
        "g": "d99735", "G": "f5c347", "H": "ffe794", "l": "fff4c8",
        "w": "597a95", "W": "9bbcca", "v": "cce1e4", "V": "eef9ee",
        "m": "43546a", "M": "75899b", "s": "b7ced3", "c": "af6942",
        "C": "e5a56a", "a": "2e67a1", "A": "51cbea", "L": "f2ffff",
    }.items()},
}

# The wings share a root at the thorax. Each pose has a distinct silhouette.
WINGS = (
    (((22,19),(11,6),(10,2),(15,1),(23,5),(26,16)),
     ((21,20),(6,11),(3,7),(4,4),(9,4),(18,9),(24,17))),
    (((22,19),(9,12),(5,8),(8,5),(14,6),(23,12),(26,17)),
     ((21,21),(5,19),(1,15),(3,12),(10,12),(20,15),(24,18))),
    (((22,19),(10,19),(5,16),(5,12),(11,11),(23,15),(26,18)),
     ((21,21),(9,26),(3,24),(2,20),(5,17),(14,17),(24,18))),
    (((22,19),(13,24),(8,24),(5,21),(7,17),(15,15),(26,16)),
     ((21,21),(14,32),(8,32),(5,29),(6,25),(13,20),(24,18))),
)


def body(pose):
    d = Drawing(WIDTH, HEIGHT)
    far, near = WINGS[pose]
    d.face("W", *far, edge="w")
    d.line("v", far[1], far[2], far[3], far[4])
    d.face("v", *near, edge="w")
    d.line("V", near[1], near[2], near[3], near[4])
    d.line("W", near[2], (18, 17), (22, 19))
    # Three tucked legs and a pointed stinger.
    d.line("O", (16,29),(14,34),(11,35))
    d.line("D", (22,29),(20,35),(17,36))
    d.line("O", (28,29),(29,34),(26,36))
    d.line("S", (14,33),(12,34))
    d.face("m", (8,23),(2,26),(8,28),(12,26))
    # Rounded abdomen with wrapped bands and a golden highlight.
    d.face("g", (12,18),(20,17),(26,21),(27,27),(22,33),
           (13,33),(7,29),(6,25),(8,21))
    d.face("G", (10,21),(16,19),(23,20),(24,24),(20,28),
           (11,29),(8,26), edge="")
    d.face("D", (12,19),(16,18),(14,23),(15,28),(19,32),
           (14,33),(10,29),(10,24), edge="O")
    d.line("S", (13,21),(12,25),(13,28))
    d.face("D", (21,18),(25,20),(22,24),(23,29),(25,30),
           (22,32),(19,28),(18,23), edge="O")
    d.line("H", (8,23),(9,22))
    d.line("H", (16,20),(18,19))
    d.line("b", (10,30),(13,32))
    # Plush thorax and cheek, big glossy compound eye.
    d.face("b", (24,17),(30,17),(34,22),(34,29),(29,33),
           (24,32),(21,28),(21,21))
    d.face("g", (23,20),(27,18),(30,20),(31,26),(28,30),(24,28), edge="")
    d.face("G", (31,16),(38,16),(42,19),(44,24),(43,29),
           (39,32),(33,31),(30,28),(29,23),(29,19))
    d.line("H", (31,19),(34,17),(38,17))
    d.line("g", (32,29),(35,30),(39,30),(42,28))
    d.face("D", (36,19),(39,19),(42,22),(42,25),(40,27),
           (37,27),(35,25),(35,21))
    d.line("S", (36,23),(37,25),(39,26))
    d.line("L", (37,20),(38,20),(37,21))
    d.line("O", (40,29),(41,28))
    d.line("O", (33,17),(31,13),(29,12))
    d.line("O", (38,16),(40,12),(43,11))
    d.line("G", (29,12),(30,12))
    d.line("H", (42,11),(43,11))
    # Copper-strapped generator, with a vented metal case and dual terminals.
    d.line("O", (25,18),(26,23),(28,27))
    d.line("c", (26,19),(27,23),(29,26))
    d.line("C", (26,20),(27,21))
    d.face("m", (18,8),(23,6),(29,8),(32,12),(31,18),(27,21),
           (19,19),(16,15),(16,11))
    d.face("M", (18,9),(23,7),(28,9),(26,12),(19,12), edge="")
    d.face("D", (27,12),(31,12),(30,17),(27,19), edge="")
    d.line("s", (18,10),(19,9),(23,8))
    d.line("C", (19,13),(19,17),(26,19))
    d.line("c", (20,13),(20,17),(26,18))
    d.line("O", (22,13),(22,16))
    d.line("O", (24,13),(24,17))
    d.line("M", (23,13),(23,16))
    d.line("A", (28,14),(29,14),(29,15))
    # Insulators and the two bright high-voltage contacts.
    for x, y in ((19,7),(27,7)):
        d.line("O", (x,y+2),(x,y-3))
        d.line("m", (x-1,y),(x+1,y))
        d.line("s", (x-1,y-2),(x+1,y-2))
        d.line("A", (x-1,y-3),(x+1,y-3))
        d.line("L", (x,y-3),(x,y-3))
    return d.rows


# Eight hand-keyed overlays. Every main arc begins at a generator terminal.
ARCS = (
    (((19,4),(16,6),(17,10),(12,13),(13,17),(9,22)), ((27,4),(31,6),(30,10),(34,13),(32,20))),
    (((27,4),(32,5),(31,8),(36,10),(35,14),(39,18)), ((19,4),(17,8),(20,11),(15,16),(18,21),(14,26))),
    (((19,4),(16,4),(13,8),(15,11),(9,15),(10,20),(7,25)), ((27,4),(29,8),(26,11),(30,15),(27,23))),
    (((19,4),(22,7),(19,11),(23,14),(19,18),(23,24),(20,29)), ((27,4),(32,6),(31,11),(36,15),(33,22))),
    (((27,4),(30,3),(34,7),(32,10),(38,13),(40,20),(43,24)), ((19,4),(15,8),(17,12),(12,16),(15,22))),
    (((19,4),(14,7),(15,10),(9,13),(11,18),(15,23),(12,29)), ((27,4),(30,8),(28,11),(33,15),(31,19))),
    (((27,4),(25,8),(30,10),(28,15),(32,19),(28,25),(30,30)), ((19,4),(17,6),(18,9),(14,13),(15,18))),
    (((19,4),(15,5),(16,9),(12,12),(14,17),(10,22),(13,26)), ((27,4),(31,7),(33,10),(30,13),(35,17),(36,23))),
)


def electricity(index):
    d = Drawing(WIDTH, HEIGHT)
    for points in ARCS[index]:
        d.line("a", *((x-1,y) for x,y in points))
        d.line("a", *((x+1,y) for x,y in points))
        d.line("A", *points)
        d.line("L", *points[:3])
        d.line("L", *points[-2:])
        x,y = points[-1]
        d.line("A", (x-2,y+2), (x-2,y+2))
        d.line("L", (x+2,y-2), (x+2,y-2))
    return d.rows


def atlas():
    sheet = []
    for frames in ([body(i) for i in range(4)], [electricity(i) for i in range(8)]):
        for y in range(HEIGHT):
            row = [pixel for frame in frames for pixel in frame[y]]
            sheet.append(row + ["."] * (8*WIDTH-len(row)))
    return sheet


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = png_bytes(atlas(), palette=PALETTE)
    if args.check:
        if OUTPUT.read_bytes() != data:
            parser.error("Bee atlas differs from the original pixel drawing")
    else:
        OUTPUT.write_bytes(data)
