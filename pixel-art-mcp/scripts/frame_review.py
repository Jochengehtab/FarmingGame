#!/usr/bin/env python3
"""Local frame review for the FarmingGame atlases, with pixel-space annotations."""

import argparse
import hashlib
import io
import json
import math
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sys
import threading
from urllib.parse import parse_qs, urlencode, urlsplit
from uuid import uuid4

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from export_original_characters import ROLES, SPIN, DIRECTIONS

LABELS = {
    "hero": "Dein Held",
    "worker": "Arbeiter",
    "blade": "Klingenkaempfer",
    "shield": "Schildkaempfer",
    "spark": "Magier",
    "guard": "Feindlicher Waechter",
    "archer": "Bogenschuetze",
    "enemy_worker": "Feindlicher Arbeiter",
    "marshal": "Boeser Held",
}
ACTIONS = {
    "idle": "Stand",
    "walk": "Laufen",
    "attack": "Angriff",
    "spin": "Drehangriff",
    "float": "Treiben",
    "swim": "Schwimmen",
}
FACING = (
    ("front", "Vorne", 0, False),
    ("front_left", "Vorne links", 1, False),
    ("left", "Links", 2, False),
    ("back_left", "Hinten links", 3, False),
    ("back", "Hinten", 4, False),
    ("back_right", "Hinten rechts", 3, True),
    ("right", "Rechts", 2, True),
    ("front_right", "Vorne rechts", 1, True),
)


def catalog():
    return {
        "roles": [
            {"id": role, "label": LABELS[role], "spin": role in SPIN} for role in ROLES
        ],
        "actions": ACTIONS,
        "directions": [
            {"id": name, "label": label, "row": row, "mirror": mirror}
            for name, label, row, mirror in FACING
        ],
        "source_frames": 924,
    }


def frame_info(role, action, direction, index):
    if role not in ROLES or action not in ACTIONS:
        raise ValueError("Unbekannte Figur oder Animation")
    facing = next((f for f in FACING if f[0] == direction), None)
    if facing is None:
        raise ValueError("Unbekannte Richtung")
    _, _, row, mirror = facing
    profile = "swim" if action in ("float", "swim") else "land"
    count = 1 if action in ("idle", "float") else 6
    if not 0 <= index < count or (action == "spin" and role not in SPIN):
        raise ValueError("Ungueltiger Frame")
    if action == "spin":
        row, mirror = 5, False
    column = (
        0
        if action in ("idle", "float")
        else index + (7 if action in ("attack", "spin") else 1)
    )
    number = ROLES.index(role)
    cell = 32 if profile == "swim" else 64
    if profile == "swim":
        atlas, x, y = "swim_sprites.png", column * cell, (number * 5 + row) * cell
    elif role == "hero":
        atlas, x, y = "hero_sprites.png", column * cell, row * cell
    else:
        unit = number - 1
        atlas, x, y = (
            "camp_unit_sprites.png",
            (unit // 4 * 13 + column) * cell,
            (unit % 4 * 6 + row) * cell,
        )
    base = "idle" if action == "float" else action
    name = f"spin_{index+1}" if action == "spin" else f"{base}_{DIRECTIONS[row]}"
    if count > 1 and action != "spin":
        name += f"_{index+1}"
    duration = {
        "idle": 500,
        "float": 500,
        "walk": 63 if role == "hero" else 100,
        "attack": 63,
        "spin": 142,
        "swim": 125,
    }[action]
    return {
        "id": f"{role}/{profile}/{name}",
        "role": role,
        "profile": profile,
        "action": action,
        "direction": direction,
        "canonical_direction": "spin" if row == 5 else DIRECTIONS[row],
        "mirror": mirror,
        "index": index,
        "row": row,
        "column": column,
        "name": name,
        "atlas": atlas,
        "rect": [x, y, cell, cell],
        "cell": cell,
        "duration_ms": duration,
        "anchor": [cell // 2, 28 if profile == "swim" else 56],
    }


class Frames:
    def __init__(self, assets):
        self.assets = assets
        self.cache = {}
        self.lock = threading.Lock()

    def atlas(self, name):
        path = self.assets / name
        stamp = path.stat().st_mtime_ns
        with self.lock:
            if name not in self.cache or self.cache[name][0] != stamp:
                with Image.open(path) as image:
                    self.cache[name] = stamp, image.convert("RGBA")
            return self.cache[name][1]

    def read(self, info, cracks=False):
        x, y, w, h = info["rect"]
        sprite = self.atlas(info["atlas"]).crop((x, y, x + w, y + h))
        if cracks and info["role"] == "marshal":
            name = (
                "marshal_swim_cracks.png"
                if info["profile"] == "swim"
                else "marshal_cracks.png"
            )
            x, y = info["column"] * w, info["row"] * h
            sprite.alpha_composite(self.atlas(name).crop((x, y, x + w, y + h)))
        version = hashlib.sha256(sprite.tobytes()).hexdigest()
        if info["mirror"]:
            sprite = sprite.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        return sprite, version

    def sequence(self, role, action, direction, cracks):
        frames = []
        bounds = []
        for i in range(1 if action in ("idle", "float") else 6):
            info = frame_info(role, action, direction, i)
            image, version = self.read(info, cracks)
            info["version"] = version
            info["url"] = "/api/frame?" + urlencode(
                {
                    "role": role,
                    "action": action,
                    "direction": direction,
                    "index": i,
                    "cracks": int(cracks),
                    "v": version[:12],
                }
            )
            frames.append(info)
            box = image.getchannel("A").getbbox()
            if box:
                bounds.append(box)
        size = frames[0]["cell"]
        # A stable square crop for the entire clip keeps the anchor and marks
        # in the same position while stepping through or playing the frames.
        if bounds:
            l, t, r, b = (
                min(v[0] for v in bounds),
                min(v[1] for v in bounds),
                max(v[2] for v in bounds),
                max(v[3] for v in bounds),
            )
            span = min(size, max(32, max(r - l, b - t) + 6))
            x, y = max(0, min(size - span, (l + r - span) // 2)), max(
                0, min(size - span, (t + b - span) // 2)
            )
        else:
            x = y = 0
            span = size
        return {"frames": frames, "crop": [x, y, span, span]}


def png_bytes(image):
    stream = io.BytesIO()
    image.save(stream, format="PNG")
    return stream.getvalue()


def transform_marks(marks, cell, mirror):
    if not mirror:
        return marks
    return [
        {"type": mark["type"], "points": [[cell - x, y] for x, y in mark["points"]]}
        for mark in marks
    ]


def validate_marks(marks, cell):
    if not isinstance(marks, list) or len(marks) > 30:
        raise ValueError("Zu viele Markierungen")
    result = []
    for mark in marks:
        kind = mark.get("type")
        points = mark.get("points", [])
        if (
            kind not in ("ellipse", "freehand")
            or not 2 <= len(points) <= 1024
            or (kind == "ellipse" and len(points) != 2)
        ):
            raise ValueError("Ungueltige Markierung")
        clean = []
        for point in points:
            if len(point) != 2 or not all(
                isinstance(v, (int, float)) and math.isfinite(v) and 0 <= v <= cell
                for v in point
            ):
                raise ValueError("Markierung ausserhalb des Bildes")
            clean.append([round(v, 3) for v in point])
        result.append({"type": kind, "points": clean})
    return result


class Reviews:
    def __init__(self, folder, frames):
        self.folder = folder.resolve()
        self.folder.mkdir(parents=True, exist_ok=True)
        self.previews = self.folder / "previews"
        self.previews.mkdir(exist_ok=True)
        self.path = self.folder / "reviews.json"
        self.frames = frames
        self.lock = threading.Lock()
        self.notes = (
            json.loads(self.path.read_text(encoding="utf-8"))["notes"]
            if self.path.is_file()
            else []
        )
        if not self.path.is_file():
            self.persist()

    def listing(self):
        with self.lock:
            return {"notes": list(self.notes), "path": str(self.path)}

    def persist(self):
        tmp = self.path.with_suffix(".tmp")
        tmp.write_text(
            json.dumps({"format": 1, "notes": self.notes}, indent=2, ensure_ascii=False)
            + "\n",
            encoding="utf-8",
        )
        tmp.replace(self.path)
        lines = [
            "# Frame-Feedback",
            "",
            "Koordinaten in JSON beziehen sich auf das ungespiegelte native Atlasfeld.",
            "",
        ]
        for n in self.notes:
            f = n["frame"]
            lines += [
                f"## {LABELS[f['role']]} – {f['name']}",
                "",
                n["comment"],
                "",
                f"- Atlas: `{f['atlas']}`, Zelle `{f['rect']}`",
                f"- Bild: `{n['preview']}`",
                f"- Markierungen: {len(n['marks'])}, ID `{n['id']}`",
                "",
            ]
        (self.folder / "feedback.md").write_text("\n".join(lines), encoding="utf-8")

    def save(self, data):
        info = frame_info(
            data["role"], data["action"], data["direction"], int(data["index"])
        )
        cracks = bool(data.get("cracks")) and info["role"] == "marshal"
        sprite, version = self.frames.read(info, cracks)
        marks = validate_marks(data.get("marks", []), info["cell"])
        comment = data.get("comment", "").strip()
        if not comment or len(comment) > 4000:
            raise ValueError(
                "Bitte eine Beschreibung mit maximal 4000 Zeichen eingeben"
            )
        if data.get("version") != version:
            raise ValueError(
                "Das Sprite wurde inzwischen geaendert. Bitte den Frame neu laden."
            )
        note_id = data.get("id") or uuid4().hex
        if len(note_id) != 32 or any(ch not in "0123456789abcdef" for ch in note_id):
            raise ValueError("Ungueltige Kommentar-ID")
        now = datetime.now(timezone.utc).isoformat()
        filename = f"previews/{note_id}.png"
        raw_filename = f"previews/{note_id}-original.png"
        scale = 8
        image = Image.new(
            "RGB", (sprite.width * scale, sprite.height * scale), "#33404d"
        )
        enlarged = sprite.resize(image.size, Image.Resampling.NEAREST)
        image.paste(enlarged, (0, 0), enlarged)
        pen = ImageDraw.Draw(image)
        for mark in marks:
            points = [(x * scale, y * scale) for x, y in mark["points"]]
            if mark["type"] == "ellipse":
                (x1, y1), (x2, y2) = points
                pen.ellipse(
                    (min(x1, x2), min(y1, y2), max(x1, x2), max(y1, y2)),
                    outline="#ff5050",
                    width=4,
                )
            else:
                pen.line(points, fill="#ff5050", width=4, joint="curve")
        with self.lock:
            prior = next((n for n in self.notes if n["id"] == note_id), None)
            note = {
                "id": note_id,
                "frame": info,
                "version": version,
                "cracks": cracks,
                "comment": comment,
                "marks": transform_marks(marks, info["cell"], info["mirror"]),
                "preview": filename,
                "original": raw_filename,
                "created_at": prior["created_at"] if prior else now,
                "updated_at": now,
            }
            image.save(self.folder / filename)
            sprite.save(self.folder / raw_filename)
            if prior:
                self.notes[self.notes.index(prior)] = note
            else:
                self.notes.append(note)
            self.persist()
        return note

    def delete(self, note_id):
        with self.lock:
            self.notes = [n for n in self.notes if n["id"] != note_id]
            self.persist()


def handler_for(frames, reviews):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            pass

        def reply(self, status, data, mime, cache="no-store"):
            self.send_response(status)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", cache)
            self.end_headers()
            self.wfile.write(data)

        def json_reply(self, status, value):
            self.reply(
                status,
                json.dumps(value, ensure_ascii=False).encode(),
                "application/json; charset=utf-8",
            )

        def do_GET(self):
            route = urlsplit(self.path)
            q = parse_qs(route.query)
            field = lambda name, default: q.get(name, [default])[0]
            try:
                if route.path == "/":
                    self.reply(
                        200,
                        Path(__file__).with_suffix(".html").read_bytes(),
                        "text/html; charset=utf-8",
                    )
                elif route.path == "/api/catalog":
                    self.json_reply(200, catalog())
                elif route.path == "/api/reviews":
                    self.json_reply(200, reviews.listing())
                elif route.path == "/api/sequence":
                    self.json_reply(
                        200,
                        frames.sequence(
                            field("role", "hero"),
                            field("action", "walk"),
                            field("direction", "right"),
                            field("cracks", "0") == "1",
                        ),
                    )
                elif route.path == "/api/frame":
                    info = frame_info(
                        field("role", "hero"),
                        field("action", "walk"),
                        field("direction", "right"),
                        int(field("index", "0")),
                    )
                    sprite, version = frames.read(info, field("cracks", "0") == "1")
                    cache = (
                        "private, max-age=86400, immutable"
                        if field("v", "") == version[:12]
                        else "no-store"
                    )
                    self.reply(200, png_bytes(sprite), "image/png", cache)
                elif route.path == "/api/preview":
                    name = field("name", "")
                    if "/" in name or "\\" in name or not name.endswith(".png"):
                        raise ValueError("Ungueltige Vorschau")
                    self.reply(200, (reviews.previews / name).read_bytes(), "image/png")
                else:
                    self.json_reply(404, {"error": "Nicht gefunden"})
            except (ValueError, KeyError, TypeError, OSError) as exc:
                self.json_reply(400, {"error": str(exc)})

        def do_POST(self):
            try:
                size = int(self.headers.get("Content-Length", "0"))
                if not 0 < size <= 1024 * 1024:
                    raise ValueError("Ungueltige Anfrage")
                data = json.loads(self.rfile.read(size))
                if self.path == "/api/reviews":
                    self.json_reply(200, reviews.save(data))
                elif self.path == "/api/delete":
                    reviews.delete(data["id"])
                    self.json_reply(200, {"ok": True})
                else:
                    self.json_reply(404, {"error": "Nicht gefunden"})
            except (ValueError, KeyError, TypeError, OSError) as exc:
                self.json_reply(400, {"error": str(exc)})

    return Handler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8766)
    parser.add_argument(
        "--reviews",
        type=Path,
        default=ROOT / "pixel-art-mcp" / "workspace" / "frame-reviews",
    )
    args = parser.parse_args()
    frames = Frames(ROOT / "assets")
    reviews = Reviews(args.reviews, frames)
    with ThreadingHTTPServer(
        ("127.0.0.1", args.port), handler_for(frames, reviews)
    ) as server:
        print(f"Frame-Reviewer: http://127.0.0.1:{server.server_port}/", flush=True)
        print(f"Feedback: {reviews.path}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
