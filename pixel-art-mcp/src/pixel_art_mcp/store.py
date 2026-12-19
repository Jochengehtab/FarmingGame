"""Transactional project files. Each revision has a snapshot and ordered changes."""
import copy
import json
import re
import sqlite3
from contextlib import contextmanager, closing
from datetime import datetime, timezone
from pathlib import Path

from PIL import Image
from .raster import (DEFAULT_PALETTE, PROFILES, TRANSPARENT, blank, draw_operations,
                     frame_for, new_frame, palette_colors)


def encode(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"))


def identifier(name):
    if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_-]{0,79}", name):
        raise ValueError("IDs must contain 1–80 letters, digits, underscores or hyphens")
    return name


class Store:
    def __init__(self, root):
        self.root = Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True)

    def path(self, project):
        return self.root / (identifier(project) + ".sqlite3")

    @contextmanager
    def connection(self, project, create=False):
        path = self.path(project)
        if not create and not path.is_file():
            raise ValueError(f"Unknown project {project}")
        with closing(sqlite3.connect(path, timeout=30)) as db:
            db.row_factory = sqlite3.Row
            with db:
                yield db

    def create(self, project, width=32, height=32, palette=None, anchor=None,
               profile="free", frame="idle_front", layer="base"):
        identifier(frame)
        identifier(layer)
        if profile in PROFILES:
            width, height, anchor, _, _ = PROFILES[profile]
        elif profile != "free":
            raise ValueError("Profile must be free, land or swim")
        if not 1 <= width <= 256 or not 1 <= height <= 256:
            raise ValueError("Width and height must be 1..256")
        anchor = list(anchor or [width // 2, height - 1])
        self.check_anchor(anchor, width, height)
        palette = {"_": "#00000000", **(palette if palette is not None else DEFAULT_PALETTE)}
        palette_colors(palette)
        state = {"format": 1, "width": width, "height": height, "profile": profile,
                 "anchor": anchor, "palette": palette, "layers": [layer], "frames": {},
                 "origins": [], "style": {}, "chapters": [], "animations": {}}
        state["frames"][frame] = new_frame(state, frame)
        with self.connection(project, create=True) as db:
            db.execute("BEGIN IMMEDIATE")
            db.execute("CREATE TABLE IF NOT EXISTS events (revision INTEGER PRIMARY KEY, "
                       "request_id TEXT UNIQUE, request TEXT, event TEXT, state TEXT, "
                       "undo TEXT, redo TEXT, result TEXT)")
            row = db.execute("SELECT 1 FROM events LIMIT 1").fetchone()
            if row:
                raise ValueError(f"Project {project} already exists; open it instead")
            self.insert(db, 0, None, {}, {"kind": "create", "label": "Create project"}, state, [], [], {})
        return self.describe(project)

    @staticmethod
    def check_anchor(anchor, width, height):
        if (len(anchor) != 2 or any(type(v) is not int for v in anchor)
                or not (0 <= anchor[0] <= width and 0 <= anchor[1] <= height)):
            raise ValueError("Anchor must be on or inside canvas bounds")

    @staticmethod
    def row(db, revision=None):
        row = (db.execute("SELECT * FROM events ORDER BY revision DESC LIMIT 1").fetchone()
               if revision is None else db.execute("SELECT * FROM events WHERE revision=?", (revision,)).fetchone())
        if row is None:
            raise ValueError(f"Unknown revision {revision}")
        return row

    def state(self, project, revision=None):
        with self.connection(project) as db:
            row = self.row(db, revision)
            return row["revision"], json.loads(row["state"])

    def describe(self, project, revision=None):
        rev, state = self.state(project, revision)
        state.setdefault("animations", {})
        for frame in state["frames"].values():
            del frame["pixels"]
        return {"project": project, "revision": rev, **state}

    @staticmethod
    def insert(db, revision, request_id, request, event, state, undo, redo, result):
        event = {"revision": revision, "time": datetime.now(timezone.utc).isoformat(),
                 "request_id": request_id, **event}
        db.execute("INSERT INTO events VALUES (?,?,?,?,?,?,?,?)", (revision, request_id, encode(request),
                   encode(event), encode(state), encode(undo), encode(redo), encode(result)))

    def mutate(self, project, expected_revision, request_id, request, action):
        if not request_id:
            raise ValueError("request_id is required")
        with self.connection(project) as db:
            db.execute("BEGIN IMMEDIATE")
            prior = db.execute("SELECT request,result FROM events WHERE request_id=?", (request_id,)).fetchone()
            full_request = {"expected_revision": expected_revision, **request}
            if prior:
                if json.loads(prior["request"]) != full_request:
                    raise ValueError("request_id already used with different arguments")
                return json.loads(prior["result"])
            row = self.row(db)
            current = row["revision"]
            if current != expected_revision:
                raise ValueError(f"Revision conflict: expected {expected_revision}, current {current}")
            state = json.loads(row["state"])
            undo, redo = json.loads(row["undo"]), json.loads(row["redo"])
            revision = current + 1
            kind = request["kind"]
            event = {**request}
            result = {"project": project, "revision": revision}
            if kind in ("undo", "redo"):
                source, destination = (undo, redo) if kind == "undo" else (redo, undo)
                if not source:
                    raise ValueError(f"Nothing to {kind}")
                target = source.pop()
                destination.append(target)
                restored = target - 1 if kind == "undo" else target
                state = json.loads(self.row(db, restored)["state"])
                # Chapter markers describe the recording and survive artwork undo.
                state["chapters"] = json.loads(row["state"])["chapters"]
                event["target_revision"] = target
            else:
                event_data, extra = action(state, revision)
                event.update(event_data)
                result.update(extra)
                if kind != "chapter":
                    undo.append(revision)
                    redo.clear()
            self.insert(db, revision, request_id, full_request, event, state, undo, redo, result)
            return result

    def draw(self, project, frame, layer, expected_revision, request_id, label, operations,
             actor="agent", session="default"):
        if not operations or len(operations) > 2048:
            raise ValueError("Provide 1..2048 operations per batch")
        request = dict(kind="draw", frame=frame, layer=layer, label=label, operations=operations,
                       actor=actor, session=session)
        def action(state, revision):
            changes = draw_operations(state, frame, layer, operations)
            indices = {pixel[0] for patch in changes for pixel in patch["pixels"]}
            w = state["width"]
            bounds = [min(i % w for i in indices), min(i // w for i in indices),
                      max(i % w for i in indices)+1, max(i // w for i in indices)+1] if indices else None
            return {"patches": changes}, {"changed_pixels": len(indices), "bounds": bounds}
        return self.mutate(project, expected_revision, request_id, request, action)

    def edit_frame(self, state, data, create):
        name = identifier(data["name"])
        if create:
            if name in state["frames"]:
                raise ValueError(f"Frame {name} already exists")
            item = (copy.deepcopy(frame_for(state, data["copy_from"])) if data.get("copy_from")
                    else new_frame(state, name))
            item["name"] = name
        else:
            if data.get("copy_from"):
                raise ValueError("copy_from is only supported when creating frames")
            item = frame_for(state, name)
        for key in ("anchor", "row", "column", "duration_ms"):
            if key in data:
                item[key] = data[key]
        self.check_anchor(item["anchor"], state["width"], state["height"])
        if (any(type(item[k]) is not int or item[k] < 0 for k in ("row", "column"))
                or type(item["duration_ms"]) is not int or not 1 <= item["duration_ms"] <= 60000):
            raise ValueError("Invalid frame slot or duration")
        state["frames"][name] = item
        return item

    def animation_batch(self, project, expected_revision, request_id, label, frames,
                        actor="agent", session="default"):
        if not 1 <= len(frames) <= 64:
            raise ValueError("Provide 1..64 frame edits per batch")
        if sum(len(drawing["operations"]) for frame in frames for drawing in frame["drawings"]) > 4096:
            raise ValueError("Provide at most 4096 drawing operations per animation batch")
        request = dict(kind="animation_batch", label=label, frames=frames, actor=actor, session=session)

        def action(state, revision):
            patches = []
            changed_frames = []
            for index, data in enumerate(frames):
                name = data["name"]
                try:
                    before = copy.deepcopy(state["frames"].get(name))
                    item = self.edit_frame(state, data, data["create"])
                    if before != item:
                        patches.append({"frame": name, "before_frame": before,
                                        "after_frame": copy.deepcopy(item)})
                    for drawing in data["drawings"]:
                        patches.extend(draw_operations(state, name, drawing["layer"], drawing["operations"]))
                except (ValueError, KeyError, TypeError) as error:
                    raise ValueError(f"Frame edit {index} ({name}): {error}") from error
                if name not in changed_frames:
                    changed_frames.append(name)
            changed_pixels = {(patch["frame"], patch["layer"], pixel[0])
                              for patch in patches if "pixels" in patch for pixel in patch["pixels"]}
            return {"patches": patches, "affected_frames": changed_frames}, {
                "frames": changed_frames, "changed_pixels": len(changed_pixels)}

        return self.mutate(project, expected_revision, request_id, request, action)

    def edit(self, project, expected_revision, request_id, kind, label, data,
             actor="agent", session="default"):
        request = dict(kind=kind, label=label, data=data, actor=actor, session=session)
        def action(state, revision):
            if kind == "chapter":
                state["chapters"].append({"revision": revision, "label": label})
            elif kind == "layer_add":
                name = identifier(data["name"])
                if name in state["layers"]:
                    raise ValueError("Layer already exists")
                state["layers"].append(name)
                for frame in state["frames"].values():
                    frame["pixels"][name] = blank(state)
            elif kind == "layer_order":
                order = data["layers"]
                if sorted(order) != sorted(state["layers"]):
                    raise ValueError("Provide every layer exactly once")
                state["layers"] = order
            elif kind == "palette":
                palette = {**state["palette"], **data["colors"]}
                palette_colors(palette)
                state["palette"] = palette
            elif kind in ("frame_add", "frame_update"):
                self.edit_frame(state, data, kind == "frame_add")
            elif kind == "frame_order":
                order = data["frames"]
                if sorted(order) != sorted(state["frames"]):
                    raise ValueError("Provide every frame exactly once")
                state["frames"] = {key: state["frames"][key] for key in order}
            elif kind == "frame_remove":
                name = data["name"]
                frame_for(state, name)
                if len(state["frames"]) == 1:
                    raise ValueError("Keep at least one frame")
                for clip, animation in state.get("animations", {}).items():
                    if any(step["frame"] == name for step in animation["steps"]):
                        raise ValueError(f"Frame {name} is used by animation {clip}; edit the clip first")
                del state["frames"][name]
            elif kind == "clip_set":
                name = identifier(data["name"])
                steps = data["steps"]
                if not 1 <= len(steps) <= 256:
                    raise ValueError("Provide 1..256 animation steps")
                for step in steps:
                    frame_for(state, step["frame"])
                    duration = step.get("duration_ms")
                    if duration is not None and (type(duration) is not int or not 1 <= duration <= 60000):
                        raise ValueError("Invalid step duration")
                playback = data.get("playback", "loop")
                if playback not in ("loop", "once", "pingpong"):
                    raise ValueError("Playback must be loop, once or pingpong")
                state.setdefault("animations", {})[name] = {"steps": steps, "playback": playback}
            elif kind == "clip_remove":
                name = data["name"]
                animations = state.get("animations", {})
                if name not in animations:
                    raise ValueError(f"Unknown animation {name}")
                del animations[name]
            elif kind == "style":
                state["style"] = data
            elif kind == "origin":
                if not isinstance(data.get("source"), str) or not data["source"]:
                    raise ValueError("Origin requires a source")
                if type(data.get("approved", False)) is not bool:
                    raise ValueError("approved must be boolean")
                state["origins"].append(data)
            elif kind == "import":
                # Only read from the workspace's imports directory.
                name = data["file"]
                path = (self.root / "imports" / name).resolve()
                if not path.is_relative_to(self.root / "imports"):
                    raise ValueError("Import must be inside workspace/imports")
                with Image.open(path) as source:
                    if source.size != (state["width"], state["height"]):
                        raise ValueError("Import dimensions must match canvas")
                    image = source.convert("RGBA")
                pixels = []
                for value in image.getdata():
                    key = TRANSPARENT if not value[3] else "#" + bytes(value).hex()
                    state["palette"][key] = "#" + bytes(value).hex() if key != TRANSPARENT else "#00000000"
                    pixels.append(key)
                item = frame_for(state, data["frame"])
                if data["layer"] not in state["layers"]:
                    raise ValueError("Unknown import layer")
                item["pixels"][data["layer"]] = pixels
                state["origins"].append({"source": name, "permission": data.get("permission", ""),
                                         "approved": False})
            elif kind == "origin_update":
                if type(data.get("approved", False)) is not bool:
                    raise ValueError("approved must be boolean")
                if type(data["index"]) is not int or not 0 <= data["index"] < len(state["origins"]):
                    raise ValueError("Unknown origin index")
                state["origins"][data["index"]].update({k: v for k, v in data.items() if k != "index"})
            else:
                raise ValueError(f"Unknown edit {kind}")
            return {}, {}
        return self.mutate(project, expected_revision, request_id, request, action)

    def records(self, project, revision=None):
        with self.connection(project) as db:
            last = self.row(db, revision)["revision"]
            return [(json.loads(row["event"]), json.loads(row["state"])) for row in
                    db.execute("SELECT event,state FROM events WHERE revision<=? ORDER BY revision", (last,))]

    def fork(self, project, revision, target):
        with self.connection(project) as source, self.connection(target, create=True) as dest:
            dest.execute("BEGIN IMMEDIATE")
            if dest.execute("SELECT 1 FROM sqlite_master WHERE name='events'").fetchone():
                raise ValueError("Target project already exists")
            self.row(source, revision)
            dest.execute(source.execute("SELECT sql FROM sqlite_master WHERE name='events'").fetchone()[0])
            dest.executemany("INSERT INTO events VALUES (?,?,?,?,?,?,?,?)", source.execute(
                "SELECT * FROM events WHERE revision<=? ORDER BY revision", (revision,)))
            row = self.row(dest)
            state = json.loads(row["state"])
            state["forked_from"] = {"project": project, "revision": revision}
            self.insert(dest, revision+1, None, {}, {"kind": "fork", "label": f"Fork {project}@{revision}"},
                        state, [], [], {})
        return self.describe(target)
