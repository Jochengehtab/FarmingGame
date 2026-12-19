"""Integer pixel operations, palette management and image inspection."""
from PIL import Image, ImageDraw

TRANSPARENT = "_"
# Color families from the FarmingGame building and unit sprite palettes.
DEFAULT_PALETTE = {
    "_": "#00000000", "ink": "#242938", "skin": "#e1ac7b",
    "skinLight": "#f4c993", "skinShade": "#a9624b", "straw": "#e7bc67",
    "strawLight": "#ffdd91", "strawShade": "#bf9149", "blue": "#2361e8",
    "blueShade": "#17388f", "blueLight": "#6aaaff", "red": "#de223c",
    "redShade": "#8b162e", "brown": "#564037", "white": "#fffefa",
}
PROFILES = {"land": (64, 64, [32, 56], 13, 6), "swim": (32, 32, [16, 28], 7, 5)}


def rgba(value):
    if not isinstance(value, str) or not value.startswith("#") or len(value) not in (7, 9):
        raise ValueError("Colors must be #RRGGBB or #RRGGBBAA")
    return tuple(bytes.fromhex(value[1:] + ("ff" if len(value) == 7 else "")))


def palette_colors(palette):
    colors = {key: rgba(value) for key, value in palette.items()}
    if colors.get(TRANSPARENT) != (0, 0, 0, 0):
        raise ValueError("Reserved color _ must be #00000000")
    if any(not key or any(c.isspace() for c in key) for key in colors):
        raise ValueError("Palette keys must be nonempty and contain no spaces")
    return colors


def blank(state):
    return [TRANSPARENT] * (state["width"] * state["height"])


def new_frame(state, name, anchor=None, row=0, column=0, duration_ms=120):
    return {"name": name, "anchor": anchor or state["anchor"].copy(), "row": row,
            "column": column, "duration_ms": duration_ms,
            "pixels": {layer: blank(state) for layer in state["layers"]}}


def frame_for(state, frame):
    if frame not in state["frames"]:
        raise ValueError(f"Unknown frame {frame}; available: {list(state['frames'])}")
    return state["frames"][frame]


def draw_operations(state, frame, layer, operations):
    pixels = frame_for(state, frame)["pixels"].get(layer)
    if pixels is None:
        raise ValueError(f"Unknown layer {layer}; available: {state['layers']}")
    width, height = state["width"], state["height"]

    def point(value):
        if (not isinstance(value, (list, tuple)) or len(value) != 2 or
                any(type(v) is not int for v in value) or
                not (0 <= value[0] < width and 0 <= value[1] < height)):
            raise ValueError(f"Point {value} outside x=0..{width-1}, y=0..{height-1}")
        return tuple(value)

    def color(value):
        if value not in state["palette"]:
            raise ValueError(f"Unknown color {value}; available: {list(state['palette'])}")
        return value

    patches = []
    for index, operation in enumerate(operations):
        try:
            before = pixels.copy()
            kind = operation["op"]
            if kind == "translate":
                x, y, w, h = operation["region"]
                dx, dy = operation["offset"]
                if w < 1 or h < 1:
                    raise ValueError("Region must have positive width and height")
                point([x, y])
                point([x+w-1, y+h-1])
                point([x+dx, y+dy])
                point([x+dx+w-1, y+dy+h-1])
                for py in range(y, y+h):
                    for px in range(x, x+w):
                        pixels[py*width+px] = TRANSPARENT
                for py in range(y, y+h):
                    for px in range(x, x+w):
                        key = before[py*width+px]
                        if key != TRANSPARENT:
                            pixels[(py+dy)*width+px+dx] = key
            elif kind == "raster":
                x, y = point(operation["at"])
                rows = operation["rows"]
                if not rows or not rows[0] or any(len(row) != len(rows[0]) for row in rows):
                    raise ValueError("Raster rows must form a nonempty rectangle")
                point([x + len(rows[0]) - 1, y + len(rows) - 1])
                for dy, row in enumerate(rows):
                    for dx, key in enumerate(row):
                        pixels[(y + dy) * width + x + dx] = color(key)
            else:
                mask = Image.new("1", (width, height))
                pen = ImageDraw.Draw(mask)
                key = TRANSPARENT if kind in ("erase", "erase_rect") else color(operation["color"])
                if kind in ("pixel", "erase"):
                    pen.point(point(operation["at"]), fill=1)
                elif kind == "line":
                    points = [point(p) for p in operation["points"]]
                    if len(points) < 2:
                        raise ValueError("Line needs at least two points")
                    pen.line(points, fill=1)
                elif kind == "polygon":
                    points = [point(p) for p in operation["points"]]
                    if len(points) < 3:
                        raise ValueError("Polygon needs at least three points")
                    pen.polygon(points, fill=1)
                elif kind in ("rect", "erase_rect"):
                    a, b = [point(p) for p in operation["points"]]
                    pen.rectangle((a, b), fill=1)
                else:
                    raise ValueError(f"Unknown operation {kind}")
                for i, marked in enumerate(mask.getdata()):
                    if marked:
                        pixels[i] = key
            changes = [[i, old, new] for i, (old, new) in enumerate(zip(before, pixels)) if old != new]
            patches.append({"frame": frame, "layer": layer, "pixels": changes})
        except (ValueError, KeyError, TypeError) as error:
            raise ValueError(f"Operation {index}: {error}") from error
    return patches


def render(state, frame, layer=None):
    colors = palette_colors(state["palette"])
    size = state["width"], state["height"]
    target = Image.new("RGBA", size)
    item = frame_for(state, frame)
    for name in [layer] if layer else state["layers"]:
        image = Image.new("RGBA", size)
        image.putdata([colors[key] for key in item["pixels"][name]])
        target.alpha_composite(image)
    return target


def inspect_pixels(state, frame, layer=None, region=None):
    image = render(state, frame, layer)
    colors = palette_colors(state["palette"])
    lookup = {value: key for key, value in colors.items()}
    lookup[(0, 0, 0, 0)] = TRANSPARENT
    w, h = image.size
    x, y, rw, rh = region or (0, 0, w, h)
    if x < 0 or y < 0 or rw < 1 or rh < 1 or x + rw > w or y + rh > h:
        raise ValueError("Region must fit inside the canvas")
    opaque = {(x, y) for y in range(h) for x in range(w) if image.getpixel((x, y))[3]}
    isolated = sorted((x, y) for x, y in opaque if not any(
        (x+dx, y+dy) in opaque for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy))
    def key_at(px, py):
        value = image.getpixel((px, py))
        return lookup.get(value, "#" + bytes(value).hex())
    rows = [[key_at(px, py) for px in range(x, x+rw)] for py in range(y, y+rh)]
    bbox = image.getbbox()
    anchor = frame_for(state, frame)["anchor"]
    return {"region": [x, y, rw, rh], "rows": rows, "palette": state["palette"],
            "bounds": bbox, "isolated_pixels": isolated, "anchor": anchor,
            "bottom_minus_anchor": bbox[3] - anchor[1] if bbox else None}
