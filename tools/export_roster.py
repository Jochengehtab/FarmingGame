#!/usr/bin/env python3
"""Import the approved pixelart exports. Pass the design directory and the foot-only stomp export."""
import argparse
from itertools import accumulate
from pathlib import Path

import draw_hero_growth as growth
from export_pack_graphics import ASSETS, DIRECTIONS, GESTURES, ROLES, ROOT, extract, mcp_layer, packed, read_json, read_png, rgba_png, sheet_frames

HEADER = ROOT / "src/engine/view/roster_timing.h"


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
    for folder, pivot, times, *prepared in sources:
        frames, durations = (prepared[0], times) if prepared else sheet_frames(folder)
        if durations != times or len(frames) != len(times) or not 0 < len(times) <= 72 or min(times) <= 0:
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


def detach_shot(source, shots, tag):
    """Keep the original pixels. Only the released projectile is aimed independently in game."""
    folder, pivot, times = source
    frames, durations = sheet_frames(folder)
    if durations != times:
        raise ValueError(f"Incorrect timing for {folder}")
    body, effect = [], []
    for i, frame in enumerate(frames):
        # Insect stages have an empty gap between the moving body and the projectile
        # after launch. Their charging frames stay attached to the original sprite.
        release, seam = {"hive": (7, 66), "ball": (21, 61 if i < 24 else 66 if i < 33 else 75),
                         "ring": (21, 67 if i < 32 else 81), "salve": (15, 80)}[tag]
        split = 4*seam if i >= release else len(frame[0])
        body.append([row[:split] + bytes(len(row)-split) for row in frame])
        effect.append([bytes(split) + row[split:] for row in frame])
    shots.append((*source, effect))
    return (*source, body)


def marshal_spells(dawn, catalog, shots):
    """Keep the original cast and aura in every direction. Aim the beam and blades at the live target."""
    actors = []
    for direction in DIRECTIONS:
        for tag in ("attack4", "attack5"):
            clip = catalog[f"marshal/{direction}/{tag}"]
            folder = dawn / "clips" / clip["body"]
            times = clip["durations"]
            if tag == "attack5":
                actors.append((folder, (32, 56), times))
                continue
            project = read_json(dawn / "mcp" / (clip["project"] + ".json"))
            frames, durations = sheet_frames(folder)
            if times != durations:
                raise ValueError(f"Incorrect timing for {folder}")
            dx, dy = clip["pivot"][0]-32, clip["pivot"][1]-56
            for i, body in enumerate(frames):
                aura = [bytearray(row) for row in mcp_layer(project, tag, i, project["layers"][0])]
                for y, row in enumerate(body):
                    for x in range(0, len(row), 4):
                        if row[x+3] and 0 <= y+dy < len(aura):
                            aura[y+dy][4*dx+x:4*dx+x+4] = row[x:x+4]
                frames[i] = aura
            actors.append((folder, clip["pivot"], times, frames))

    for tag, pivot in (("attack4", (86, 70)), ("attack5", (46, 73))):
        clip = catalog[f"marshal/left/{tag}"]
        project = read_json(dawn / "mcp" / (clip["project"] + ".json"))
        sequence = project["animations"][tag]
        # The rain's ground circle follows the blades, the beam's aura follows the caster.
        foreground = sequence["layerCels"]["shot"] = {}
        for i in range(len(clip["durations"])):
            ring = sequence["layerCels"]["under"].get(str(i), []) if tag == "attack5" else []
            foreground[str(i)] = ring + sequence["cels"].get(str(i), [])
        frames = [mcp_layer(project, tag, i, {"name": "shot", "ops": []}) for i in range(len(foreground))]
        shots.append((clip["project"], pivot, clip["durations"], frames))
    return actors


def flower_growth(land, water):
    """Align the game's existing animated plants to the approved flower hero cells."""
    frames = [None] * (113 * growth.PHASES)
    palette = dict(growth.ORGANIC)
    palette["_"] = (0, 0, 0, 0)
    for profile, atlas, size, columns, start in (("land", land, 64, 13, 0), ("swim", water, 32, 7, 78)):
        for row, column in ((r, c) for r in range(6 if profile == "land" else 5) for c in range(columns)):
            if row == 5 and column < 7:
                continue
            cell = extract(atlas, column*size, row*size, size, size)
            pixels = [bytes(line[x:x+4]) if line[x+3] else "_" for line in cell for x in range(0, len(line), 4)]
            palette.update({key: key for key in set(pixels) if key != "_"})
            for phase in range(growth.PHASES):
                # Grow only behind the compact rose. Her face and hands stay legible.
                pose = growth.frame(pixels, palette, pixels, profile, row, column, phase)
                index = (start + row*columns + column)*growth.PHASES + phase
                frames[index] = [b"".join(bytes(palette[p]) for p in line) for line in pose]
                if profile == "land" and column == 0:
                    # Slots 65..69 are unused by the spin. Keep just the plants for gestures and attacks.
                    frames[(65+row)*growth.PHASES+phase] = [
                        b"".join(bytes(4) if isinstance(p, bytes) else bytes(palette[p]) for p in line)
                        for line in pose]
    return packed(frames, growth.WIDTH, growth.HEIGHT, growth.COLUMNS)


def flower_hits(root):
    # The side view leaves both impacts completely clear of the player. Keep them
    # at their original pixel scale so they can be positioned on a live target.
    frames = []
    for tag, start, end in (("attack4", 23, 33), ("attack5", 17, 38)):
        folder = root / "bluetenflug" / "hero" / "left" / tag
        cells, _ = sheet_frames(folder)
        for cell in cells[start:end]:
            if tag == "attack4":
                # Discard the tail that points back to the fixed bow in the scene.
                frame = extract((160, 128, cell), 0, 46, 48, 48)
                frames.append([bytes(32)+row+bytes(32) for row in frame])
            else:
                frames.append(extract((160, 128, cell), 10, 40, 64, 56))
    return packed(frames, 64, 56, 8)


def movement(root, check):
    original = root / "morgenrot" / "assets"
    flower = root / "entwurf" / "assets"
    land = read_png(flower / "hero_sprites.png")
    camp = read_png(original / "camp_unit_sprites.png")
    water = read_png(original / "swim_sprites.png")
    # The first five swim rows are reserved for the player.
    water[2][:160] = read_png(flower / "swim_sprites.png")[2][:160]
    if (land[:2], camp[:2], water[:2]) != ((832, 384), (1664, 1536), (224, 1440)):
        raise ValueError("Unexpected movement atlas layout")
    for name, data in (("flower", rgba_png(land[2])), ("camp", rgba_png(camp[2])), ("petals", flower_hits(root)),
                       ("swim", rgba_png(water[2])), ("growth", flower_growth(land, water))):
        asset = ASSETS / f"roster_{name}.png"
        if check:
            if read_png(asset) != read_png(data):
                raise ValueError(f"Out of date: {asset}")
        else:
            asset.write_bytes(data)


def head_motion(folder, role, tags):
    """Follow the replacement head cels, or the torso track on the two spell clips."""
    def anchor(op):
        kind, x, y, _ = op.split(maxsplit=3)
        if kind != "grid":
            raise ValueError(f"Unknown head drawing: {kind}")
        return int(x), int(y)

    for direction in DIRECTIONS:
        project = read_json(folder / "mcp" / f"{role}-{direction.replace('_', '-')}.json")
        head = next(layer for layer in project["layers"] if layer["name"] == "blossom")
        x, y = anchor(head["ops"][0])
        for tag in tags:
            clip = project["animations"][tag]
            torso = clip.get("tracks", {}).get("torso")
            if torso:
                yield tuple(tuple(p or (0, 0)) for p in torso)
                continue
            cels = clip.get("layerCels", {}).get("blossom", {})
            path = []
            for i in range(len(clip["durations"])):
                ops = cels.get(str(i), [])
                if ops[:1] == ["box - 0 0 64 64"]:
                    xx, yy = anchor(ops[1])
                    path.append((xx-x, yy-y))
                else:
                    path.append((0, 0))
            yield tuple(path)


def export(root, stomp, check):
    movement(root, check)
    timelines, offsets = {}, {}
    declarations = []

    def store(name, sources, paths=None):
        data, clips = bank(name, sources)
        asset = ASSETS / f"roster_{name}.png"
        if check:
            if read_png(asset) != read_png(data):
                raise ValueError(f"Out of date: {asset}")
        else:
            asset.write_bytes(data)
        declarations.append(f'inline constexpr Sheet<{len(clips)}> {name}{{"assets/{asset.name}", {{{{')
        for (*params, ends), path in zip(clips, paths if paths is not None else [None]*len(clips), strict=True):
            timeline = timelines.setdefault(ends, len(timelines))
            fields = ", ".join(map(str, params))
            if path is not None and len(path) != len(ends):
                raise ValueError(f"Attachment timing differs for {name}")
            mark = "" if path is None else f", offsets{offsets.setdefault(path, len(offsets))}"
            declarations.append(f"    {{{fields}, timing{timeline}{mark}}},")
        declarations.append("}}};")
        print(name, sum(len(clip[-1]) for clip in clips), "frames", len(data), "bytes", flush=True)

    shots = []
    rock = root / "brummfels-wucht"
    golem = read_json(rock / "clips.json")
    clips = {c["id"]: c for c in golem["clips"]}
    store("brummfels", [(stomp if tag == "stomp" else rock / clips[tag]["folder"], golem["origin"], clips[tag]["ms"])
                        for tag in ("idle", "watch", "valve", "finch", "check", "stomp", "walk", "ford")])

    dawn = root / "morgenrot"
    catalog = read_json(dawn / "clips.json")["clips"]
    flower = root / "bluetenflug"
    petals = read_json(flower / "clips.json")["clips"]

    def source(key):
        if key.startswith("hero/"):
            clip = petals[key]
            if key.endswith(("attack4", "attack5")):
                # The full scenes contain a fixed dummy target. Use their body-only layers in game.
                return flower / "sprite" / key.split("/", 1)[1], (32, 56), clip["durations"]
            return flower / clip["folder"], clip["pivot"], clip["durations"]
        clip = catalog[key]
        return (dawn / clip["sheet"]).parent, clip["pivot"], clip["durations"]

    standard = (*GESTURES, "attack", "attack2", "attack3")
    spells = ("attack4", "attack5")
    for role in ROLES:
        paths = head_motion(flower if role == "hero" else dawn, role, standard) if role in ("hero", "marshal") else None
        store(role, [source(f"{role}/{direction}/{tag}") for direction in DIRECTIONS for tag in standard], paths)
    declarations.append(f"inline constexpr int marshalShots = {len(shots)};")
    store("eclipse", marshal_spells(dawn, catalog, shots), head_motion(dawn, "marshal", spells))
    store("rose", [source(f"hero/{direction}/{tag}") for direction in DIRECTIONS for tag in spells],
          head_motion(flower, "hero", spells))
    declarations.append(f"inline constexpr int beeShots = {len(shots)};")
    store("bee", [source("biene/right/" + tag) for tag in ("flight", "radio", "nectar", "polish", "dance", "dash")]
          + [detach_shot(source("biene/right/" + tag), shots, tag=tag) for tag in ("hive", "ball")])
    declarations.append(f"inline constexpr int dragonflyShots = {len(shots)};")
    # Keep the compact body and recoil from the MCP scene. Both lasers aim at the live target.
    laser = catalog["libelle/right/doppellaser"]
    scene = read_json(dawn / "mcp" / (laser["project"] + ".json"))
    actor = scene["animations"][laser["animation"]]["actors"][0]
    path = actor["path"]
    if [key[0] for key in path] != list(range(len(laser["durations"]))):
        raise ValueError("Expected one dragonfly position per laser frame")
    laser_offsets = ", ".join(f"{{{x-actor['x']}, {y-actor['y']}}}" for _, x, y in path)
    declarations.append("inline constexpr std::array<int,2> laserPath[]{" + laser_offsets + "};")
    store("dragonfly", [source("libelle/right/" + tag) for tag in ("schweben", "heart", "scope", "key", "glow")]
          + [(dawn / "clips" / laser["body"], (32, 32), laser["durations"])]
          + [detach_shot(source("libelle/right/" + tag), shots, tag=tag) for tag in ("ring", "salve")])
    store("volley", shots)

    lines = ["// Generated by tools/export_roster.py from pixelart clip timings.", "#pragma once",
             '#include "engine/view/roster_sheet.h"', "", "namespace RosterSprites {"]
    for ends, index in timelines.items():
        lines.append(f"inline constexpr int timing{index}[]{{" + ", ".join(map(str, ends)) + "};")
    for path, index in offsets.items():
        pairs = ", ".join(f"{{{x}, {y}}}" for x, y in path)
        lines.append(f"inline constexpr std::array<int,2> offsets{index}[]{{" + pairs + "};")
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
