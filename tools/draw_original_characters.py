#!/usr/bin/env python3
"""Rebuild the earlier flower-folk reference collection from its hand-plotted source."""
import argparse
import gzip
import json
from pathlib import Path
import shutil
import sqlite3

from PIL import Image, ImageDraw

from character_art import DESIGNS, DIRECTIONS, PALETTE, land_pose, swim_pose
from export_original_characters import poses_for, place
from pixel_png import png_bytes

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_WORKSPACE = ROOT / "art" / "character-draws"


def rasterize(size, operations):
    keys = list(PALETTE)
    colors = {key: i for i, key in enumerate(keys)}
    image = Image.new("I", (size, size), colors["_"])
    pen = ImageDraw.Draw(image)
    for operation in operations:
        kind = operation["op"]
        if kind == "raster":
            x, y = operation["at"]
            for dy, row in enumerate(operation["rows"]):
                for dx, key in enumerate(row):
                    image.putpixel((x+dx, y+dy), colors[key])
        elif kind == "pixel":
            pen.point(tuple(operation["at"]), fill=colors[operation["color"]])
        elif kind == "line":
            pen.line([tuple(p) for p in operation["points"]], fill=colors[operation["color"]])
        elif kind == "polygon":
            pen.polygon([tuple(p) for p in operation["points"]], fill=colors[operation["color"]])
        elif kind == "rect":
            pen.rectangle([tuple(p) for p in operation["points"]], fill=colors[operation["color"]])
        else:
            raise ValueError(f"Unknown drawing operation {kind}")
    return [keys[i] for i in image.getdata()]


def draw_project(design, profile, args):
    project = f"original-{design.name}-{profile}-{args.run}"
    size = 64 if profile == "land" else 32
    anchor = [32,56] if profile == "land" else [16,28]
    layers = ["base", "head", "foreground"]
    if design.name == "marshal":
        layers.append("cracks")
    state = {"format": 1, "width": size, "height": size, "profile": profile,
             "anchor": anchor, "palette": PALETTE, "layers": layers, "frames": {},
             "origins": [{"source": "Original hand-plotted plant folk",
                          "permission": "Original artwork created for this project; final commercial release review pending",
                          "approved": False}],
             "style": {"collection": "FarmingGame original flower folk", "design": design.name,
                       "native_grid": 32, "light": "upper left", "source": "tools/character_art.py"},
             "chapters": [], "animations": {}}
    if design.name in ("hero", "marshal"):
        state["origins"].append({"source": "assets/character1_idle.png",
                                 "permission": "User confirmed ownership and requested exact reuse",
                                 "approved": True})

    database = args.workspace / (project + ".sqlite3")
    if database.exists():
        raise FileExistsError(f"Use a new --run suffix: {database}")
    revision = 0

    def record(db, label, drawings):
        nonlocal revision
        event = {"revision": revision, "label": label, "kind": "animation_batch", "drawings": drawings}
        state["chapters"].append({"revision": revision, "label": label})
        db.execute("INSERT INTO events VALUES (?,?,?)", (revision, json.dumps(event), json.dumps(state)))
        revision += 1

    def pose(name, row, column, duration, drawings):
        layer_ops = dict(drawings)
        state["frames"][name] = {
            "name": name, "anchor": anchor, "row": row, "column": column, "duration_ms": duration,
            "pixels": {layer: rasterize(size, layer_ops.get(layer, [])) for layer in layers}}
        return {"frame": name, "drawings": drawings}

    def clip(name, names, playback="loop"):
        state["animations"][name] = {"steps": [{"frame": item} for item in names], "playback": playback}

    with sqlite3.connect(database) as db:
        db.execute("CREATE TABLE events (revision INTEGER PRIMARY KEY, event TEXT, state TEXT)")
        for row, direction in enumerate(DIRECTIONS):
            idle = f"idle_{direction}"
            if profile == "land":
                drawings = [pose(idle, row, 0, 500, land_pose(design, row, "idle"))]
                for action, offset, duration in (("walk", 1, 63 if design.name == "hero" else 100),
                                                 ("attack", 7, 63)):
                    names = [f"{action}_{direction}_{i+1}" for i in range(6)]
                    drawings.extend(pose(name, row, i+offset, duration, land_pose(design, row, action, i))
                                    for i, name in enumerate(names))
                    clip(f"{action}_{direction}", names, "once" if action == "attack" else "loop")
            else:
                drawings = [pose(idle, row, 0, 500, swim_pose(design, row, 0))]
                names = [f"swim_{direction}_{i+1}" for i in range(6)]
                drawings.extend(pose(name, row, i+1, 125, swim_pose(design, row, i+1))
                                for i, name in enumerate(names))
                clip(f"swim_{direction}", names)
            clip(idle, [idle])
            record(db, f"{design.name}: {direction} - {profile}", drawings)
        if profile == "land" and design.spin:
            names = [f"spin_{i+1}" for i in range(6)]
            turns = ((0,False),(1,False),(3,False),(4,False),(3,True),(1,True))
            drawings = [pose(name, 5, i+7, 142, land_pose(design, direction, "attack", i, mirror))
                        for i, (name, (direction, mirror)) in enumerate(zip(names, turns))]
            clip("spin", names, "once")
            record(db, f"{design.name}: full spin", drawings)
        frames, palette, cracks = poses_for(state, design.name, profile)

    destination = args.sources / f"{design.name}-{profile}.sqlite3.gz"
    temporary = destination.with_suffix(".tmp")
    with database.open("rb") as source, temporary.open("wb") as raw:
        with gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0) as compressed:
            shutil.copyfileobj(source, compressed)
    temporary.replace(destination)

    preview = args.workspace / "original-character-previews" / args.run / design.name
    preview.mkdir(parents=True, exist_ok=True)
    columns, rows = (13,6) if profile == "land" else (7,5)
    atlas = [["_"] * (columns*size) for _ in range(rows*size)]
    place(atlas, frames, size, 0, 0)
    (preview / f"{profile}-atlas.png").write_bytes(png_bytes(atlas, palette=palette))
    for clip_name in ("walk_left", "attack_front_left", "spin") if profile == "land" else ("swim_left", "swim_front"):
        if clip_name not in state["animations"]:
            continue
        images, durations = [], []
        for step in state["animations"][clip_name]["steps"]:
            item = state["frames"][step["frame"]]
            slot = item["row"], item["column"]
            image = Image.new("RGBA", (size,size))
            pixels = frames[slot].copy()
            for i, key in enumerate(cracks.get(slot, [])):
                if key != "_":
                    pixels[i] = key
            image.putdata([palette[key] for key in pixels])
            images.append(image.resize((size*6,size*6), Image.Resampling.NEAREST))
            durations.append(item["duration_ms"])
        images[0].save(preview / f"{clip_name}.gif", save_all=True, append_images=images[1:],
                       duration=durations, loop=0, disposal=2)
        sheet = Image.new("RGBA", (size*4*len(images), size*4))
        for i, image in enumerate(images):
            sheet.paste(image.resize((size*4,size*4), Image.Resampling.NEAREST), (i*size*4,0))
        sheet.save(preview / f"{clip_name}.png")
    print(f"{project}: {len(frames)} frames recorded in {destination}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace", type=Path, default=DEFAULT_WORKSPACE)
    parser.add_argument("--sources", type=Path, default=DEFAULT_WORKSPACE/"sources")
    parser.add_argument("--roles", nargs="+", choices=[d.name for d in DESIGNS], default=[d.name for d in DESIGNS])
    parser.add_argument("--run", default="plant-v1", help="Unique project suffix for a new drawing run")
    args = parser.parse_args()
    args.workspace.mkdir(parents=True, exist_ok=True)
    args.sources.mkdir(parents=True, exist_ok=True)
    for design in DESIGNS:
        if design.name in args.roles:
            for profile in ("land", "swim"):
                draw_project(design, profile, args)
