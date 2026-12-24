#!/usr/bin/env python3
"""Import the approved pixelart exports. Pass the design directory and the foot-only stomp export."""
import argparse
from itertools import accumulate
from pathlib import Path

import draw_hero_growth as growth
from export_pack_graphics import ASSETS, DIRECTIONS, GESTURES, ROLES, ROOT, extract, packed, read_json, read_png, rgba_png, sheet_frames

HEADER = ROOT / "src/engine/view/roster_timing.h"
MOTIONS = ("idle", "idle2", "idle3", "idle4", "idle5", "attack", "attack2", "attack3", "move", "move2")


def trim(frames):
    """Keep one bounding box for the entire clip, including single-pixel effects."""
    left, top, right, bottom = len(frames[0][0]) // 4, len(frames[0]), 0, 0
    for frame in frames:
        for y, row in enumerate(frame):
            alpha = row[3::4]
            if alpha.strip(b"\0"):
                left = min(left, len(alpha) - len(alpha.lstrip(b"\0")))
                right = max(right, len(alpha.rstrip(b"\0")))
                top, bottom = min(top, y), max(bottom, y+1)
    if right <= left:
        raise ValueError("Empty clip")
    return left, top, right, bottom


def bank(name, sources):
    """Pack trimmed clips into rows. Retain the authored anchor and every frame time."""
    rows, clips = [], []
    width = 0
    for folder, pivot, times in sources:
        frames, durations = sheet_frames(folder)
        if durations != times or not 0 < len(times) <= 72 or min(times) <= 0:
            raise ValueError(f"Incorrect timing for {folder}")
        x, y, end_x, end_y = trim(frames)
        w, h = end_x-x, end_y-y
        cols = min(len(frames), 1536 // w)
        width = max(width, cols*w)
        clips.append((len(rows), cols, w, h, pivot[0]-x, pivot[1]-y, tuple(accumulate(times))))
        for start in range(0, len(frames), cols):
            for line in range(y, end_y):
                rows.append(b"".join(frame[line][4*x:4*end_x] for frame in frames[start:start+cols]))
    if len(rows) > 4096:
        raise ValueError(f"Texture too tall for {name}")
    rows = [line.ljust(4*width, b"\0") for line in rows]
    return packed([rows], width, len(rows), 1), clips


def flower_growth(land, water):
    """Align the game's existing animated plants to the approved flower hero cells."""
    frames = [None] * (113 * growth.PHASES)
    palette = dict(growth.ORGANIC)
    palette["_"] = (0, 0, 0, 0)
    for profile, atlas, size, columns, start in (("land", land, 64, 13, 0), ("swim", water, 32, 7, 78)):
        mask = ["_"] * (size*size)
        for row, column in ((r, c) for r in range(6 if profile == "land" else 5) for c in range(columns)):
            if row == 5 and column < 7:
                continue
            cell = extract(atlas, column*size, row*size, size, size)
            pixels = [bytes(line[x:x+4]) if line[x+3] else "_" for line in cell for x in range(0, len(line), 4)]
            palette.update({key: key for key in set(pixels) if key != "_"})
            for phase in range(growth.PHASES):
                pose = growth.frame(pixels, palette, mask, profile, row, column, phase)
                index = (start + row*columns + column)*growth.PHASES + phase
                frames[index] = [b"".join(bytes(palette[p]) for p in line) for line in pose]
    return packed(frames, growth.WIDTH, growth.HEIGHT, growth.COLUMNS)


def movement(dawn, check):
    original = dawn / "assets"
    land = read_png(original / "hero_sprites.png")
    camp = read_png(original / "camp_unit_sprites.png")
    water = read_png(original / "swim_sprites.png")
    if (land[:2], camp[:2], water[:2]) != ((832, 384), (1664, 1536), (224, 1440)):
        raise ValueError("Unexpected movement atlas layout")
    for name, data in (("flower", rgba_png(land[2])), ("camp", rgba_png(camp[2])),
                       ("swim", rgba_png(water[2])), ("growth", flower_growth(land, water))):
        asset = ASSETS / f"roster_{name}.png"
        if check:
            if read_png(asset) != read_png(data):
                raise ValueError(f"Out of date: {asset}")
        else:
            asset.write_bytes(data)


def export(root, stomp, check):
    movement(root / "morgenrot", check)
    timelines = {}
    declarations = []

    def store(name, sources):
        data, clips = bank(name, sources)
        asset = ASSETS / f"roster_{name}.png"
        if check:
            if read_png(asset) != read_png(data):
                raise ValueError(f"Out of date: {asset}")
        else:
            asset.write_bytes(data)
        declarations.append(f'inline constexpr Sheet<{len(clips)}> {name}{{"assets/{asset.name}", {{{{')
        for *params, ends in clips:
            timeline = timelines.setdefault(ends, len(timelines))
            fields = ", ".join(map(str, params))
            declarations.append(f"    {{{fields}, timing{timeline}}},")
        declarations.append("}}};")
        print(name, sum(len(clip[-1]) for clip in clips), "frames", len(data), "bytes", flush=True)

    grove = root / "morgenhain"
    roster = read_json(grove / "figuren.json")["figures"]
    for figure in roster:
        clips = {c["tag"]: c for c in figure["clips"]}
        store(figure["id"], [(grove / clips[tag]["folder"], (37, 56), clips[tag]["ms"]) for tag in MOTIONS])

    rock = root / "brummfels-wucht"
    golem = read_json(rock / "clips.json")
    clips = {c["id"]: c for c in golem["clips"]}
    store("brummfels", [(stomp if tag == "stomp" else rock / clips[tag]["folder"], golem["origin"], clips[tag]["ms"])
                        for tag in ("idle", "watch", "valve", "finch", "check", "stomp", "walk")])

    dawn = root / "morgenrot"
    catalog = read_json(dawn / "clips.json")["clips"]

    def source(key):
        clip = catalog[key]
        return (dawn / clip["sheet"]).parent, clip["pivot"], clip["durations"]

    for role in ROLES:
        store(role, [source(f"{role}/{direction}/{tag}") for direction in DIRECTIONS
                     for tag in (*GESTURES, "attack", "attack2", "attack3")])
    store("eclipse", [source(f"marshal/{direction}/attack{variant}") for direction in DIRECTIONS for variant in (4, 5)])
    store("rose", [source(f"hero/{direction}/attack{variant}") for direction in DIRECTIONS for variant in (4, 5)])
    store("bee", [source("biene/right/" + tag) for tag in ("flight", "radio", "nectar", "polish", "dance", "ball")])
    store("dragonfly", [source("libelle/right/" + tag)
                        for tag in ("schweben", "heart", "scope", "key", "glow", "ring", "salve")])

    lines = ["// Generated by tools/export_roster.py from pixelart clip timings.", "#pragma once",
             '#include "engine/view/roster_sheet.h"', "", "namespace RosterSprites {"]
    for ends, index in timelines.items():
        lines.append(f"inline constexpr int timing{index}[]{{" + ", ".join(map(str, ends)) + "};")
    lines.extend(declarations)
    lines.append("} // namespace RosterSprites")
    text = "\n".join(lines) + "\n"
    if check:
        if HEADER.read_text() != text:
            raise ValueError(f"Out of date: {HEADER}")
    else:
        HEADER.write_text(text, newline="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("designs", type=Path)
    parser.add_argument("stomp", type=Path, help="Reviewed Brummfels stamp without the lava pillars")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    export(args.designs, args.stomp, args.check)
