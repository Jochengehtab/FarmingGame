#!/usr/bin/env python3
"""Draw the nine characters' swimming poses on a native 32-pixel grid."""

import argparse
import json
from pathlib import Path

from draw_building_sprites import Drawing, png_bytes

CELL = 32
OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "swim_sprites.png"
SHEETS = Path(__file__).with_name("sprite_sheets")
PALETTE = {".": (0, 0, 0, 0), "ink": (0, 0, 8, 255), "O": (0, 0, 8, 255)}

# Colors sampled from each original uniform. The head windows are plotted
# around each head, keeping the original helmet, face and hair pixels.
# Sheet, jacket, shadow, highlight, gloves, trim, five windows (left, top, right, bottom).
CHARACTERS = (
    (9, "9c0000", "390000", "ff0000", "f78400", "c62910",
     ((0,0,20,16),(0,0,18,16),(0,0,16,15),(0,0,16,14),(0,0,20,13))),
    (4, "283860", "101018", "508880", "282048", "508880",
     ((0,0,20,15),(0,0,21,16),(0,0,18,15),(0,0,18,15),(0,0,19,15))),
    (8, "a01020", "601018", "d80018", "f86020", "f8e018",
     ((10,0,26,14),(8,0,23,15),(6,0,21,14),(3,0,19,14),(0,0,15,14))),
    (12, "1040f8", "4000b8", "1078f8", "50d8f8", "e8b028",
     ((6,0,21,14),(6,0,22,14),(6,0,22,14),(6,0,22,14),(5,0,21,14))),
    (7, "b8b8b0", "486070", "f8f8e8", "908880", "e0b858",
     ((9,0,24,14),(5,0,22,14),(4,0,19,14),(3,0,18,14),(4,0,21,14))),
    (3, "4070b8", "282060", "98d0c8", "f8f8f8", "886878",
     ((7,0,24,17),(3,0,25,17),(4,0,30,17),(7,0,29,17),(6,0,29,15))),
    (2, "6088c0", "181828", "f0f0f0", "f8f8f8", "f0f0f0",
     ((5,0,21,14),(4,0,18,15),(0,0,15,14),(0,0,17,15),(5,0,21,14))),
    (1, "383070", "181828", "6088c0", "f8f8f8", "c0a058",
     ((0,0,27,21),(0,0,26,21),(0,0,25,21),(0,0,25,19),(0,0,28,17))),
    (6, "202038", "101018", "5078b0", "e0e0f0", "c8a800",
     ((8,0,24,15),(7,0,23,16),(6,0,18,14),(4,0,19,15),(0,0,18,15))),
)

# Shoulder, elbow and hand positions for the far arm and the near arm.
# Each seven-pose sequence is drawn as a rest, reach, catch, pull, exit,
# recovery and glide. Profile and rear-facing strokes have separate drawings.
FRONT = (
    (((12,21),(9,25),(7,26)), ((19,21),(22,25),(24,26))),
    (((12,21),(9,24),(6,24)), ((19,21),(22,22),(24,19))),
    (((12,21),(9,26),(7,27)), ((19,21),(23,20),(26,21))),
    (((12,21),(10,24),(10,26)), ((19,21),(24,23),(25,26))),
    (((12,21),(9,22),(6,20)), ((19,21),(21,25),(22,27))),
    (((12,21),(8,21),(5,23)), ((19,21),(21,25),(23,26))),
    (((12,21),(8,24),(6,27)), ((19,21),(22,23),(24,21))),
)
PROFILE = (
    (((15,21),(12,25),(10,26)), ((18,22),(20,25),(22,26))),
    (((15,21),(12,25),(10,26)), ((18,22),(14,22),(9,19))),
    (((15,21),(11,24),(8,25)), ((18,22),(12,22),(6,22))),
    (((15,21),(13,25),(12,26)), ((18,22),(12,25),(8,27))),
    (((15,21),(11,21),(7,20)), ((18,22),(18,25),(21,27))),
    (((15,21),(10,21),(5,24)), ((18,22),(22,22),(25,24))),
    (((15,21),(11,25),(8,27)), ((18,22),(20,23),(23,21))),
)
REAR = (
    (((12,21),(9,25),(7,26)), ((19,21),(22,25),(24,26))),
    (((12,21),(9,23),(6,23)), ((19,21),(20,18),(22,16))),
    (((12,21),(8,24),(6,26)), ((19,21),(23,18),(26,18))),
    (((12,21),(10,25),(8,27)), ((19,21),(24,22),(25,25))),
    (((12,21),(9,18),(7,16)), ((19,21),(22,25),(23,27))),
    (((12,21),(7,18),(5,20)), ((19,21),(22,25),(25,27))),
    (((12,21),(7,23),(5,26)), ((19,21),(22,22),(24,19))),
)


def load_heads():
    from PIL import Image
    layout = json.loads((SHEETS / "frames.json").read_text())
    heads = []
    for number, *colors, windows in CHARACTERS:
        with Image.open(SHEETS / f"{number}.png") as image:
            sheet = image.convert("RGBA")
        background = sheet.getpixel((0, 0))
        markers = (background, (240, 248, 0, 255), (247, 255, 0, 255))
        role = []
        for direction, (walk, window) in enumerate(zip(layout[str(number)]["walk"], windows, strict=True)):
            ox, oy, _, _ = walk[0]
            left, top, right, bottom = window
            crop = sheet.crop((ox + left, oy + top, ox + right, oy + bottom))
            pixels = []
            for y in range(crop.height):
                for x in range(crop.width):
                    # Keep the straw brim and skull clear of the old shoulder spikes.
                    if number == 1 and direction < 2 and y >= 16 and not 5 <= x < 21:
                        continue
                    rgba = crop.getpixel((x, y))
                    if rgba in markers or rgba[3] == 0:
                        continue
                    color = bytes(rgba[:3]).hex()
                    PALETTE[color] = rgba
                    pixels.append((x, y, color))
            role.append((crop.width, crop.height, pixels))
        heads.append(role)
        for color in colors:
            PALETTE[color] = (*bytes.fromhex(color), 255)
    return heads


def arm(draw, points, base, shade, light, glove):
    (sx, sy), (ex, ey), (hx, hy) = points
    # The elbow stays narrow. Short highlights describe individual bracers
    # and knuckles, while the interior fold stays in shadow.
    draw.face(shade, (sx - 1, sy - 1), (ex, ey - 1), (hx, hy - 1),
              (hx + 1, hy), (hx + 1, hy + 1), (ex, ey + 2),
              (sx + 1, sy + 2), edge="ink")
    draw.line(base, (sx, sy), (ex, ey), (hx, hy))
    draw.line(light, (sx, sy), (ex, ey))
    draw.line(glove, (hx, hy), (hx + 1, hy))
    draw.line(shade, (ex, ey + 1), (ex + 1, ey + 1))


def torso(draw, base, shade, light, trim, role, direction):
    if direction in (1, 2):
        draw.face(shade, (9,23), (12,19), (18,18), (22,20), (24,23),
                  (21,26), (16,27), (11,26))
        draw.face(base, (11,22), (14,19), (18,19), (22,21), (22,23), (18,24), (12,24), edge="")
        draw.line(light, (15,20), (18,19), (21,21))
        draw.line(trim, (13,24), (17,25), (20,24))
    else:
        draw.face(shade, (9,23), (12,20), (16,18), (20,19), (23,22), (22,25),
                  (18,27), (13,26), (10,25))
        draw.face(base, (11,23), (13,21), (17,19), (20,20), (21,23), (17,25), (13,25), edge="")
        draw.line(light, (12,22), (15,20), (18,20))
        draw.line(trim, (15,25), (19,24), (21,23))
    if role in (5, 6, 7):
        draw.line(light, (12,23), (15,23), (17,22))
        draw.line("ink", (14,21), (14,25))
        draw.line(light, (15,25), (17,25), (19,24))
    elif role in (2, 3, 4, 8):
        draw.line(shade, (18,20), (19,21), (19,23))
        draw.line(light, (20,22), (21,23))
    else:
        draw.line(shade, (13,23), (16,24), (18,23))


def pose(role, head, direction, frame):
    _, body, shade, light, glove, trim, _ = CHARACTERS[role]
    far, near = (FRONT if direction == 0 else REAR if direction >= 3 else PROFILE)[frame]
    draw = Drawing(CELL, CELL)
    arm(draw, far, shade, "ink", body, glove)
    torso(draw, body, shade, light, trim, role, direction)
    width, height, pixels = head
    x = (CELL - width) // 2 - (1 if direction in (1, 2) and width < 27 else 0)
    y = 21 + (0,0,1,2,1,0,0)[frame] - height
    for px, py, color in pixels:
        draw.rows[y + py][x + px] = color
    arm(draw, near, body, shade, light, glove)
    return draw.rows


def atlas_rows():
    sheet = [["."] * (7 * CELL) for _ in range(len(CHARACTERS) * 5 * CELL)]
    for role, views in enumerate(load_heads()):
        for direction, head in enumerate(views):
            for frame in range(7):
                for row, pixels in enumerate(pose(role, head, direction, frame)):
                    target = sheet[(role * 5 + direction) * CELL + row]
                    target[frame * CELL:(frame + 1) * CELL] = pixels
    return sheet


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    from export_original_characters import build, png_content
    data = build(OUTPUT.parents[1]/"art"/"characters")["swim_sprites.png"]
    if args.check:
        if png_content(OUTPUT.read_bytes()) != png_content(data):
            parser.error("The swim atlas differs from the hand-drawn frames")
    else:
        OUTPUT.write_bytes(data)


if __name__ == "__main__":
    main()
