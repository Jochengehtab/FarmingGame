"""Revision-based sprite, package and recording exports."""
import copy
import json
import shutil
import subprocess
import tempfile
import zipfile
from datetime import datetime
from pathlib import Path

from PIL import Image, ImageDraw
from .animation import aligned_images, resolve_animation, save_animation
from .raster import PROFILES, render
from .store import identifier


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False), encoding="utf-8")


def atlas(state, game_profile=False, clip=None):
    w, h = state["width"], state["height"]
    frames = list(state["frames"].items())
    if clip is not None:
        timeline, _ = resolve_animation(state, clip)
        names = dict.fromkeys(step["frame"] for step in timeline)
        frames = [(name, state["frames"][name]) for name in names]
    if game_profile:
        profile = state["profile"]
        if profile not in PROFILES:
            raise ValueError("Game atlas requires land or swim profile")
        _, _, anchor, cols, rows = PROFILES[profile]
        required = {(row, col) for row in range(5) for col in range(cols)}
        slots = [(item["row"], item["column"]) for _, item in frames]
        if len(set(slots)) != len(slots):
            raise ValueError("Duplicate atlas slots")
        missing = required - set(slots)
        if missing:
            raise ValueError(f"Missing required slots (row, column): {sorted(missing)}")
        if profile == "land" and any(row == 5 for row, col in slots) and not all((5, col) in slots for col in range(7, 13)):
            raise ValueError("Spin row needs all six attack frames")
        for (name, item), (row, col) in zip(frames, slots):
            if not (0 <= row < rows and 0 <= col < cols) or (row == 5 and col < 7):
                raise ValueError(f"Invalid atlas slot {name}: {(row, col)}")
            if item["anchor"] != anchor or not render(state, name).getbbox():
                raise ValueError(f"Invalid anchor or empty pose: {name}")
    else:
        cols = min(8, len(frames))
        rows = (len(frames) + cols - 1) // cols
        slots = [divmod(i, cols) for i in range(len(frames))]
    image = Image.new("RGBA", (cols*w, rows*h))
    metadata = []
    for (name, item), (row, col) in zip(frames, slots):
        x, y = col*w, row*h
        image.paste(render(state, name), (x, y))
        metadata.append({"name": name, "rect": [x, y, w, h], "anchor": item["anchor"],
                         "duration_ms": item["duration_ms"], "direction_row": item["row"],
                         "sequence_column": item["column"]})
    return image, metadata


def replay_states(records):
    """Apply recorded pixel deltas in order, snapshots for structural edits."""
    previous = None
    for event, snapshot in records:
        if event["kind"] in ("draw", "animation_batch"):
            state = copy.deepcopy(previous)
            for i, patch in enumerate(event["patches"]):
                if "after_frame" in patch:
                    if state["frames"].get(patch["frame"]) != patch["before_frame"]:
                        raise ValueError("History frame mismatch")
                    state["frames"][patch["frame"]] = copy.deepcopy(patch["after_frame"])
                else:
                    pixels = state["frames"][patch["frame"]]["pixels"][patch["layer"]]
                    for index, old, new in patch["pixels"]:
                        if pixels[index] != old:
                            raise ValueError("History pixel mismatch")
                        pixels[index] = new
                yield event, i, state
            if state != snapshot:
                raise ValueError("History snapshot mismatch")
        else:
            yield event, None, snapshot
        previous = snapshot


def video_frame(image, size, grid=False, label=""):
    w, h = size
    margin = 30 if min(size) >= 128 else 0
    scale = min((w-2*margin)//image.width, (h-2*margin)//image.height)
    if scale < 1:
        raise ValueError("Video dimensions too small for native canvas")
    enlarged = image.resize((image.width*scale, image.height*scale), Image.Resampling.NEAREST)
    canvas = Image.new("RGB", size, "#202630")
    x, y = (w-enlarged.width)//2, (h-enlarged.height)//2
    canvas.paste("#353e49", (x, y, x+enlarged.width, y+enlarged.height))
    canvas.paste(enlarged, (x, y), enlarged)
    pen = ImageDraw.Draw(canvas)
    if grid and scale >= 4:
        for dx in range(0, enlarged.width, scale):
            pen.line((x+dx, y, x+dx, y+enlarged.height-1), fill="#535d69")
        for dy in range(0, enlarged.height, scale):
            pen.line((x, y+dy, x+enlarged.width-1, y+dy), fill="#535d69")
    if label:
        pen.text((10, 9), label[:160], fill="white")
    return canvas


def replay(store, project, revision, folder, frame, start_revision=0, fps=30, seconds=30,
           mode="timelapse", size=(1080, 1920), grid=False, labels=True,
           chapters=None, animation_frames=None, animation_seconds=0, clip=None,
           follow_frames=False):
    if not 1 <= fps <= 60 or not 0 < seconds <= 600 or not 0 <= animation_seconds < seconds:
        raise ValueError("Invalid replay duration or fps")
    if mode not in ("timelapse", "protocol", "cut"):
        raise ValueError("Unknown replay mode")
    records = store.records(project, revision)
    final = records[-1][1]
    timeline, playback = resolve_animation(final, clip, animation_frames)
    if frame not in final["frames"] and not follow_frames:
        raise ValueError("Unknown replay frame")
    active_frame = frame
    clips = []
    current_chapter = None
    for event, operation, state in replay_states(records):
        if event["kind"] == "chapter":
            current_chapter = event["label"]
        edited_frame = event["patches"][operation]["frame"] if operation is not None else event.get("frame")
        if event["kind"] in ("frame_add", "frame_update"):
            edited_frame = event["data"]["name"]
        if follow_frames and edited_frame:
            active_frame = edited_frame
        elif not follow_frames and edited_frame and edited_frame != frame:
            continue
        if active_frame not in state["frames"] and follow_frames:
            candidates = list(state["frames"])
            if candidates:
                active_frame = candidates[0]
        if event["revision"] < start_revision or active_frame not in state["frames"]:
            continue
        if chapters and current_chapter not in chapters:
            continue
        clips.append((event, operation, active_frame, render(state, active_frame)))
    if not clips:
        raise ValueError("No recording steps in selection")
    total = round(seconds*fps)
    animation_count = round(animation_seconds*fps)
    drawing_count = total-animation_count
    if len(clips) > drawing_count:
        raise ValueError(f"Replay needs at least {len(clips)} drawing frames; increase duration or fps")
    weights = [1.0] * len(clips)
    if mode == "protocol":
        for i in range(len(clips)-1):
            t1 = datetime.fromisoformat(clips[i][0]["time"])
            t2 = datetime.fromisoformat(clips[i+1][0]["time"])
            weights[i] = max(1/fps, (t2-t1).total_seconds())
    else:
        for i, (event, _, _, _) in enumerate(clips):
            if event["kind"] == "chapter":
                weights[i] = 3
    weights[-1] = max(weights[-1], 5)
    remaining = drawing_count-len(clips)
    weight_sum = sum(weights)
    count = 0
    cumulative = 0.0
    previous_extra = 0
    cut_list = []
    for i, (event, operation, frame_name, image) in enumerate(clips):
        cumulative += weights[i]
        extra = remaining if i == len(clips)-1 else round(remaining*cumulative/weight_sum)
        length = 1+extra-previous_extra
        previous_extra = extra
        label = f"{event['revision']}  {frame_name}  {event.get('label', '')}" if labels else ""
        output = video_frame(image, size, grid, label)
        first = folder / f"frame-{count:06d}.png"
        output.save(first)
        for n in range(count+1, count+length):
            shutil.copyfile(first, folder / f"frame-{n:06d}.png")
        cut_list.append({"revision": event["revision"], "operation": operation, "frame": frame_name,
                         "first_frame": count, "count": length, "label": event.get("label", "")})
        count += length
    if animation_count:
        names = [step["frame"] for step in timeline]
        durations = [step["duration_ms"] for step in timeline]
        images, _ = aligned_images(final, names)
        cache = {name: video_frame(image, size, grid, "Animation" if labels else "") for name, image in images.items()}
        for n in range(animation_count):
            elapsed = n*1000/fps
            elapsed = min(elapsed, sum(durations)-1) if playback == "once" else elapsed % sum(durations)
            for name, duration in zip(names, durations):
                if elapsed < duration:
                    cache[name].save(folder / f"frame-{count+n:06d}.png")
                    break
                elapsed -= duration
        cut_list.append({"animation": names, "clip": clip, "first_frame": count, "count": animation_count})
    write_json(folder / "timeline.json", {"fps": fps, "frame_count": total, "size": size, "clips": cut_list})


def export_project(store, project, revision=None, kind="png", frame=None, options=None):
    if kind not in ("png", "atlas", "package", "history", "replay", "mp4", "gif", "apng"):
        raise ValueError(f"Unknown export type {kind}")
    options = options or {}
    revision, state = store.state(project, revision)
    frame = frame or next(iter(state["frames"]))
    parent = store.root / "exports" / identifier(project) / f"rev-{revision:06d}"
    parent.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(prefix=kind+"-", dir=parent))
    try:
        if kind == "png":
            render(state, frame).save(folder / "sprite.png")
        elif kind in ("gif", "apng"):
            metadata = save_animation(state, folder / ("animation.gif" if kind == "gif" else "animation.png"),
                                      options.get("clip"), options.get("frames"), options.get("scale", 4), kind)
            write_json(folder / "animation.json", metadata)
        elif kind in ("atlas", "package"):
            clip = options.get("clip")
            image, frames = atlas(state, options.get("game_profile", False), clip)
            image.save(folder / "sprites.png")
            animations = state.get("animations", {})
            if clip is not None:
                animations = {clip: animations[clip]}
            manifest = {"project": project, "revision": revision, "version": options.get("version", "0.1.0"),
                        "profile": state["profile"], "frames": frames, "origins": state["origins"],
                        "animations": animations}
            write_json(folder / "manifest.json", manifest)
            if kind == "package":
                license_text = options.get("license_text", "")
                approved = bool(license_text.strip()) and all(o.get("approved") and o.get("permission") for o in state["origins"])
                manifest["status"] = "release" if approved else "draft"
                write_json(folder / "manifest.json", manifest)
                (folder / "frames").mkdir()
                for name in (item["name"] for item in frames):
                    render(state, name).save(folder / "frames" / (identifier(name)+".png"))
                image.resize((image.width*2, image.height*2), Image.Resampling.NEAREST).save(folder / "preview.png")
                (folder / "LICENSE.txt").write_text(license_text, encoding="utf-8")
                with zipfile.ZipFile(folder / (manifest["status"]+".zip"), "w", zipfile.ZIP_DEFLATED) as archive:
                    for file in sorted(folder.rglob("*")):
                        if file.is_file() and file.suffix != ".zip":
                            archive.write(file, file.relative_to(folder))
        elif kind == "history":
            with (folder / "history.jsonl").open("w", encoding="utf-8") as file:
                for event, snapshot in store.records(project, revision):
                    file.write(json.dumps({"format": 1, "event": event, "state": snapshot}, ensure_ascii=False)+"\n")
        elif kind in ("replay", "mp4"):
            replay(store, project, revision, folder, frame, **options)
            if kind == "mp4":
                ffmpeg = shutil.which("ffmpeg")
                if not ffmpeg:
                    import imageio_ffmpeg
                    ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
                subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-framerate", str(options.get("fps", 30)),
                                "-i", str(folder / "frame-%06d.png"), "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2",
                                "-c:v", "libx264", "-pix_fmt", "yuv420p", str(folder / "replay.mp4")], check=True)
        else:
            raise ValueError(f"Unknown export type {kind}")
    except Exception:
        shutil.rmtree(folder)
        raise
    return {"revision": revision, "directory": str(folder), "files": [p.name for p in sorted(folder.iterdir()) if not p.name.startswith("frame-")]}
