#!/usr/bin/env python3
"""Hand-plotted flying bee, wing and leg poses and interchangeable electric arcs."""
import argparse
from pathlib import Path

from draw_building_sprites import Drawing
from pixel_png import png_bytes

WIDTH, HEIGHT = 56, 48
OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "electric_bee.png"
PALETTE = {
    ".": (0, 0, 0, 0),
    **{key: (*bytes.fromhex(rgb), 255) for key, rgb in {
        "O": "252331", "D": "413747", "S": "625365", "b": "a85d32",
        "g": "d99735", "G": "f5c347", "H": "ffe794", "l": "fff4c8",
        "w": "597a95", "W": "9bbcca", "v": "cce1e4", "V": "eef9ee",
        "m": "43546a", "M": "75899b", "s": "b7ced3", "c": "af6942",
        "C": "e5a56a", "a": "2e67a1", "A": "51cbea", "L": "f2ffff",
        "q": "18384d", "Q": "286b7c", "i": "58728b",
    }.items()},
}

# The wings share a root at the thorax. Each pose has a distinct silhouette.
WINGS = (
    (((25,23),(13,8),(12,3),(18,1),(27,6),(30,19)),
     ((24,24),(7,13),(3,9),(5,5),(11,5),(20,11),(28,20))),
    (((25,23),(10,15),(6,10),(10,6),(17,7),(27,14),(30,20)),
     ((24,25),(6,22),(1,17),(4,14),(12,14),(23,18),(28,21))),
    (((25,23),(12,23),(6,19),(5,14),(13,13),(27,17),(30,21)),
     ((24,25),(10,29),(3,27),(2,23),(6,20),(16,20),(28,21))),
    (((25,23),(15,29),(9,29),(5,25),(8,20),(18,18),(30,19)),
     ((24,25),(16,37),(9,37),(5,33),(7,29),(15,24),(28,21))),
)

# The six feet have their own slower rhythm, with alternating near/far poses.
# Each leg has a root, a bent joint and a small hooked tip.
LEGS = (
    (((17,32),(13,39),(10,40),(9,38)), ((24,34),(20,41),(17,42),(16,40)), ((30,33),(29,40),(26,41),(25,39)),
     ((19,34),(19,41),(15,44),(13,43)), ((26,35),(28,43),(24,46),(22,45)), ((33,34),(36,41),(33,44),(31,43))),
    (((17,32),(12,37),(9,36),(9,34)), ((24,34),(21,39),(17,39),(16,37)), ((30,33),(31,39),(28,41),(26,40)),
     ((19,34),(16,42),(11,43),(10,41)), ((26,35),(25,44),(21,46),(19,44)), ((33,34),(35,43),(31,45),(29,43))),
    (((17,32),(15,40),(11,42),(10,40)), ((24,34),(24,41),(20,43),(18,41)), ((30,33),(33,40),(30,43),(28,41)),
     ((19,34),(14,39),(10,38),(9,36)), ((26,35),(23,41),(19,41),(18,39)), ((33,34),(32,41),(28,42),(27,40))),
    (((17,32),(16,38),(12,41),(10,40)), ((24,34),(25,40),(21,43),(19,42)), ((30,33),(34,39),(31,42),(29,40)),
     ((19,34),(16,41),(12,43),(11,41)), ((26,35),(26,43),(22,45),(20,43)), ((33,34),(34,42),(31,44),(29,42))),
)


def legs(pose):
    d = Drawing(WIDTH, HEIGHT)
    for i, points in enumerate(LEGS[pose]):
        d.line("O", *points)
        d.line("O", *((x+1,y) for x,y in points[:-1]))
        d.line("D" if i < 3 else "S", *points[:2])
        d.line("D" if i < 3 else "b", *points[1:3])
        if i >= 3:
            d.line("G", points[1], points[1])
            d.line("g", points[2], points[2])
    return d.rows


def body(pose):
    d = Drawing(WIDTH, HEIGHT)
    far, near = WINGS[pose]
    d.face("W", *far, edge="w")
    d.line("v", far[1], far[2], far[3], far[4])
    d.face("v", *near, edge="w")
    d.line("V", near[1], near[2], near[3], near[4])
    d.line("W", near[2], (21,20), (25,23))
    d.face("m", (9,27),(2,30),(10,32),(14,30))
    # Rounded abdomen with wrapped bands and a golden highlight.
    d.face("g", (13,21),(23,20),(30,24),(31,32),(25,38),
           (15,38),(8,34),(7,29),(9,25))
    d.face("G", (11,25),(18,22),(26,23),(28,28),(23,33),
           (13,34),(9,30), edge="")
    d.face("D", (14,22),(19,21),(16,27),(17,33),(22,37),
           (16,38),(11,34),(11,28), edge="O")
    d.line("S", (15,24),(13,28),(14,33))
    d.face("D", (24,21),(29,23),(26,28),(27,34),(29,35),
           (25,37),(22,33),(21,27), edge="O")
    d.line("H", (9,28),(11,26))
    d.line("H", (18,23),(20,22))
    d.line("b", (12,35),(15,37))
    # Plush thorax and cheek, big glossy compound eyes.
    d.face("b", (28,20),(35,20),(40,25),(40,34),(34,38),
           (28,37),(24,32),(24,25))
    d.face("g", (26,24),(31,21),(35,23),(36,30),(32,34),(27,33), edge="")
    d.face("G", (36,19),(44,18),(49,21),(52,27),(51,33),
           (46,37),(38,36),(34,33),(33,27),(34,22))
    d.line("H", (35,23),(38,20),(43,19))
    d.line("g", (36,34),(40,35),(46,35),(50,32))
    # The far eye is visible as a narrow reflective curve around the cheek.
    d.line("O", (49,23),(51,26),(51,29),(50,31))
    d.line("i", (50,25),(51,27))
    d.line("L", (50,26),(50,27))
    d.face("D", (41,22),(45,22),(48,24),(49,28),(47,31),
           (43,32),(39,29),(39,25))
    d.face("S", (40,24),(43,23),(46,24),(47,26),(43,27),(40,27), edge="")
    d.line("i", (40,28),(42,30),(45,31),(47,30))
    d.line("v", (41,24),(44,23),(45,24))
    d.line("L", (41,24),(43,24))
    d.line("L", (41,25),(42,25))
    d.line("v", (42,29),(43,30))
    d.line("O", (47,34),(49,33))
    d.line("O", (38,20),(36,15),(33,14))
    d.line("O", (44,18),(47,14),(50,13))
    d.line("G", (33,14),(34,14))
    d.line("H", (49,13),(50,13))
    # Copper-strapped generator. The enlarged front has a glass discharge chamber.
    d.line("O", (29,21),(30,26),(33,31))
    d.line("c", (30,22),(31,27),(34,30))
    d.line("C", (30,23),(31,25))
    d.face("m", (17,7),(23,5),(31,6),(36,10),(37,19),(32,24),
           (19,23),(14,19),(14,11))
    d.face("M", (16,9),(23,6),(30,7),(34,10),(29,12),(17,12), edge="")
    d.line("s", (16,10),(18,8),(23,7),(28,8))
    d.face("D", (32,12),(36,11),(36,18),(32,22), edge="")
    d.line("M", (34,13),(34,15))
    d.line("M", (34,17),(34,19))
    d.line("C", (15,13),(15,19),(19,22),(30,23))
    d.line("c", (16,14),(16,19),(20,22),(30,22))
    d.face("q", (17,12),(30,12),(32,14),(32,19),(29,21),
           (19,20),(17,18))
    d.line("Q", (18,13),(28,13),(30,14))
    d.line("a", (19,19),(29,20))
    # Copper electrodes inside the transparent case.
    d.line("c", (19,14),(19,18))
    d.line("C", (20,15),(20,17))
    d.line("s", (19,15),(19,16))
    d.line("c", (30,14),(30,18))
    d.line("C", (29,15),(29,17))
    d.line("s", (30,15),(30,16))
    # Insulators and the two bright high-voltage contacts.
    for x, y in ((19,6),(32,6)):
        d.line("O", (x,y+3),(x,y-3))
        d.line("m", (x-1,y),(x+1,y))
        d.line("s", (x-1,y-2),(x+1,y-2))
        d.line("A", (x-1,y-3),(x+1,y-3))
        d.line("L", (x,y-3),(x,y-3))
    return d.rows


# Eight hand-keyed overlays. Every main arc begins at a generator terminal.
ARCS = (
    (((19,3),(15,6),(16,10),(10,14),(12,20),(9,26)), ((32,3),(37,6),(35,10),(40,15),(38,22))),
    (((32,3),(38,4),(36,8),(42,12),(40,17),(45,22)), ((19,3),(15,8),(12,12),(15,17),(11,24),(15,30))),
    (((19,3),(15,3),(11,8),(12,13),(7,18),(9,23),(7,30)), ((32,3),(37,8),(35,12),(39,17),(35,27))),
    (((19,3),(22,6),(17,9),(13,12),(14,18),(11,23),(17,33)), ((32,3),(38,5),(36,10),(42,17),(40,24))),
    (((32,3),(36,2),(40,7),(37,10),(44,15),(46,22),(50,27)), ((19,3),(14,8),(12,13),(15,18),(11,26))),
    (((19,3),(13,6),(14,10),(8,15),(10,21),(15,27),(12,34)), ((32,3),(36,8),(38,12),(41,17),(37,23))),
    (((32,3),(29,6),(34,9),(38,14),(36,20),(40,26),(35,34)), ((19,3),(16,6),(17,10),(12,14),(13,21))),
    (((19,3),(14,4),(15,8),(10,13),(12,19),(8,25),(13,31)), ((32,3),(37,7),(40,11),(37,15),(43,20),(44,27))),
)

# Discharges inside the glass chamber, connecting the two visible electrodes.
CHAMBER = (
    ((20,16),(22,14),(24,18),(26,15),(29,16)),
    ((20,16),(22,18),(24,15),(26,18),(29,16)),
    ((20,15),(23,16),(24,14),(26,17),(29,17)),
    ((20,17),(22,15),(25,17),(27,14),(29,16)),
    ((20,16),(23,18),(25,14),(27,17),(29,15)),
    ((20,15),(22,17),(24,14),(27,18),(29,16)),
    ((20,17),(23,14),(24,16),(26,18),(29,16)),
    ((20,16),(22,14),(25,16),(27,19),(29,16)),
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
    # The chamber has its own restrained cyan halo and white-hot changing core.
    path = CHAMBER[index]
    d.line("a", *((x,y+1) for x,y in path))
    d.line("A", *path)
    d.line("L", *path[1:4])
    if index % 2:
        d.line("A", path[2], (25,14), (26,13))
    else:
        d.line("A", path[2], (25,19), (27,19))
    # Reflected blue light along the glassy lower arc of the near eye.
    d.line("A", (44,30),(46,30))
    d.line("L", (44 + index % 2,30),(44 + index % 2,30))
    return d.rows


def atlas():
    sheet = []
    for frames in ([body(i) for i in range(4)], [electricity(i) for i in range(8)], [legs(i) for i in range(4)]):
        for y in range(HEIGHT):
            row = [pixel for frame in frames for pixel in frame[y]]
            sheet.append(row + ["."] * (8*WIDTH-len(row)))
    return sheet


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    from export_pack_graphics import draft_asset, read_png
    data = draft_asset("electric_bee.png")
    if args.check:
        if read_png(OUTPUT) != read_png(data):
            parser.error("Bee atlas differs from the original pixel drawing")
    else:
        OUTPUT.write_bytes(data)
