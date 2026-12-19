"""Animation timelines, anchor-aligned playback and inspection."""
from PIL import Image, ImageDraw

from .raster import frame_for, render


def resolve_animation(state, clip=None, frames=None):
    if clip is not None and frames is not None:
        raise ValueError("Select either a named animation or a list of frames")
    if clip is not None:
        animation = state.get("animations", {}).get(clip)
        if animation is None:
            raise ValueError(f"Unknown animation {clip}; available: {list(state.get('animations', {}))}")
        steps = animation["steps"]
        playback = animation["playback"]
    else:
        if not frames:
            frames = list(state["frames"])
        steps = [{"frame": name} for name in frames]
        playback = "loop"
    if not steps:
        raise ValueError("Animation needs at least one frame")
    timeline = [{"frame": step["frame"], "duration_ms": step.get("duration_ms") or
                 frame_for(state, step["frame"])["duration_ms"]} for step in steps]
    if playback == "pingpong":
        timeline += timeline[-2:0:-1]
    return timeline, playback


def aligned_images(state, names):
    anchors = {name: frame_for(state, name)["anchor"] for name in names}
    common = [max(anchor[axis] for anchor in anchors.values()) for axis in (0, 1)]
    width = common[0] + max(state["width"] - x for x, _ in anchors.values())
    height = common[1] + max(state["height"] - y for _, y in anchors.values())
    images = {}
    for name, anchor in anchors.items():
        image = Image.new("RGBA", (width, height))
        image.paste(render(state, name), (common[0]-anchor[0], common[1]-anchor[1]))
        images[name] = image
    return images, common


def animation_preview(state, clip=None, frames=None, scale=4, offset=0):
    timeline, playback = resolve_animation(state, clip, frames)
    if not 0 <= offset < len(timeline):
        raise ValueError("Preview offset outside animation")
    names = [step["frame"] for step in timeline]
    images, anchor = aligned_images(state, names)
    report = []
    previous = images[names[-1]] if playback != "once" else None
    for step in timeline:
        image = images[step["frame"]]
        bounds = image.getbbox()
        report.append({**step, "anchor": frame_for(state, step["frame"])["anchor"],
                       "relative_bounds": [v-anchor[i % 2] for i, v in enumerate(bounds)] if bounds else None,
                       "changed_pixels": sum(a != b for a, b in zip(previous.getdata(), image.getdata()))
                       if previous is not None else None})
        previous = image
    selected = report[offset:offset+24]
    w, h = next(iter(images.values())).size
    cols = min(6, len(selected))
    rows = (len(selected)+cols-1)//cols
    # Keep previews legible even for larger canvases and multiple poses.
    scale = max(1, min(scale, 4, 1920//(cols*w), 1600//(rows*h)))
    cell_w, cell_h = w*scale, h*scale + 16
    sheet = Image.new("RGB", (cols*cell_w, rows*cell_h), "#202630")
    pen = ImageDraw.Draw(sheet)
    for i, step in enumerate(selected):
        row, col = divmod(i, cols)
        x, y = col*cell_w, row*cell_h
        image = images[step["frame"]].resize((w*scale, h*scale), Image.Resampling.NEAREST)
        sheet.paste("#39434d", (x, y, x+cell_w, y+h*scale))
        sheet.paste(image, (x, y), image)
        ax, ay = min(x+cell_w-1, x+anchor[0]*scale), min(y+h*scale-1, y+anchor[1]*scale)
        pen.line((x, ay, x+cell_w-1, ay), fill="#829481")
        pen.line((ax, max(y, ay-3), ax, min(y+h*scale-1, ay+3)), fill="#f3d37d")
        pen.text((x+3, y+h*scale+2), f"{offset+i+1} {step['duration_ms']}ms", fill="white")
    return {"clip": clip, "playback": playback, "duration_ms": sum(s["duration_ms"] for s in timeline),
            "frames": names, "durations_ms": [s["duration_ms"] for s in timeline],
            "aligned_anchor": anchor, "aligned_size": [w, h], "steps": report,
            "next_offset": offset+len(selected) if offset+len(selected) < len(timeline) else None}, sheet


def save_animation(state, path, clip=None, frames=None, scale=4, kind="gif"):
    if not 1 <= scale <= 16:
        raise ValueError("Animation scale must be 1..16")
    timeline, playback = resolve_animation(state, clip, frames)
    names = [step["frame"] for step in timeline]
    images, anchor = aligned_images(state, names)
    scaled = {name: image.resize((image.width*scale, image.height*scale), Image.Resampling.NEAREST)
              for name, image in images.items()}
    sequence = [scaled[name].copy() for name in names]
    durations = [step["duration_ms"] for step in timeline]
    if kind == "gif":
        # GIF timing is measured in hundredths of a second.
        durations = [max(10, round(ms/10)*10) for ms in durations]
        loop = {} if playback == "once" else {"loop": 0}
        sequence[0].save(path, save_all=True, append_images=sequence[1:], duration=durations,
                         disposal=2, **loop)
    else:
        sequence[0].save(path, format="PNG", save_all=True, append_images=sequence[1:],
                         duration=durations, loop=1 if playback == "once" else 0,
                         disposal=0, blend=0)
    return {"clip": clip, "playback": playback, "steps": timeline, "duration_ms": sum(durations),
            "anchor": [a*scale for a in anchor], "size": list(sequence[0].size)}
