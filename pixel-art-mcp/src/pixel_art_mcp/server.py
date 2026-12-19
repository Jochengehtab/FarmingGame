"""MCP stdio entry point. All edits are addressed by project and revision."""
import argparse
import base64
import io
import json
from pathlib import Path
from typing import Annotated, Any, Literal

from mcp.server.fastmcp import FastMCP
from mcp.types import ImageContent, TextContent
from pydantic import BaseModel, Field
from PIL import Image, ImageChops

from .exports import export_project
from .raster import inspect_pixels, render
from .store import Store

Point = tuple[int, int]


class Pixel(BaseModel):
    op: Literal["pixel"] = "pixel"
    color: str
    at: Point


class Shape(BaseModel):
    op: Literal["line", "polygon", "rect"]
    color: str
    points: list[Point]


class Erase(BaseModel):
    op: Literal["erase"] = "erase"
    at: Point


class Raster(BaseModel):
    op: Literal["raster"] = "raster"
    at: Point
    rows: list[list[str]]


Operation = Annotated[Pixel | Shape | Erase | Raster, Field(discriminator="op")]


def image_content(image):
    output = io.BytesIO()
    image.save(output, format="PNG")
    return ImageContent(type="image", mimeType="image/png", data=base64.b64encode(output.getvalue()).decode())


def build_server(root):
    store = Store(root)
    mcp = FastMCP("Pixel Art MCP", instructions=(
        "Draw original pixel art using integer coordinates, named palette colors and explicit operations. "
        "Open a project, submit small labeled batches with unique request IDs and current revision, "
        "inspect the preview, correct pixels and export. Origin is upper left. '_' is transparent. "
        "Every committed edit is recorded for replay. Draw shapes manually; use layers for body parts."))

    @mcp.tool()
    def project_open(project: str, create: bool = False, width: int = 32, height: int = 32,
                     palette: dict[str, str] | None = None, anchor: Point | None = None,
                     profile: Literal["free", "land", "swim"] = "free",
                     frame: str = "idle_front", layer: str = "base") -> dict[str, Any]:
        """Create a blank canvas or open an existing project. Colors use #RRGGBB or #RRGGBBAA. Profiles set dimensions and anchor."""
        return (store.create(project, width, height, palette, anchor, profile, frame, layer)
                if create else store.describe(project))

    @mcp.tool()
    def project_list() -> list[str]:
        """List saved project IDs in the configured workspace."""
        return sorted(p.stem for p in store.root.glob("*.sqlite3"))

    @mcp.tool()
    def draw_batch(project: str, frame: str, layer: str, expected_revision: int, request_id: str,
                   label: str, operations: list[Operation], actor: str = "agent", session: str = "default") -> dict[str, Any]:
        """Apply ordered pixel, erase, line, polygon, rect or raster operations atomically. Raster rows contain palette keys. Inspect the result after each meaningful batch."""
        return store.draw(project, frame, layer, expected_revision, request_id, label,
                          [op.model_dump(mode="json") for op in operations], actor, session)

    @mcp.tool()
    def inspect(project: str, frame: str = "idle_front", revision: int | None = None,
                layer: str | None = None, region: tuple[int, int, int, int] | None = None,
                mode: Literal["preview", "raster", "report", "compare", "onion", "animation"] = "preview",
                scale: int = 8, compare_revision: int | None = None,
                neighbor: str | None = None, frames: list[str] | None = None) -> list[TextContent | ImageContent]:
        """Read exact pixel rows, inspect bounds/anchor/isolated pixels, view native and enlarged PNGs, compare revisions or overlay a neighboring pose. Animation returns a contact sheet with frame durations."""
        rev, state = store.state(project, revision)
        if not 1 <= scale <= 16:
            raise ValueError("Scale must be 1..16")
        if mode == "animation":
            names = frames or list(state["frames"])
            if not names or len(names) > 24:
                raise ValueError("Select 1..24 frames for preview")
            w, h = state["width"], state["height"]
            sheet = Image.new("RGBA", (w*len(names), h))
            for i, name in enumerate(names):
                sheet.paste(render(state, name), (i*w, 0))
            return [TextContent(type="text", text=json.dumps({"revision": rev, "frames": names,
                    "durations_ms": [state["frames"][name]["duration_ms"] for name in names]})),
                    image_content(sheet.resize((sheet.width*min(scale, 4), sheet.height*min(scale, 4)), Image.Resampling.NEAREST))]
        report = inspect_pixels(state, frame, layer, region)
        if mode != "raster":
            del report["rows"]
        result = [TextContent(type="text", text=json.dumps({"revision": rev, **report}))]
        if mode in ("report", "raster"):
            return result
        image = render(state, frame, layer)
        if mode == "compare":
            if compare_revision is None:
                raise ValueError("compare_revision required")
            _, previous = store.state(project, compare_revision)
            old = render(previous, frame, layer)
            difference = ImageChops.difference(old, image)
            result.append(TextContent(type="text", text=json.dumps({"changed_bounds": difference.getbbox(alpha_only=False),
                           "changed_pixels": sum(a != b for a, b in zip(old.getdata(), image.getdata()))})))
            result.append(image_content(old))
        if mode == "onion":
            if neighbor is None:
                raise ValueError("neighbor frame required")
            ghost = render(state, neighbor)
            ghost.putalpha(ghost.getchannel("A").point(lambda x: x//3))
            ghost.alpha_composite(image)
            image = ghost
        if region:
            x, y, w, h = region
            image = image.crop((x, y, x+w, y+h))
        result.extend([image_content(image), image_content(image.resize((image.width*scale, image.height*scale), Image.Resampling.NEAREST))])
        return result

    @mcp.tool()
    def history_list(project: str, start_revision: int = 0, end_revision: int | None = None,
                     frame: str | None = None, chapter: str | None = None,
                     offset: int = 0, limit: int = 50, include_pixels: bool = False) -> dict[str, Any]:
        """List recorded steps, optionally filter by frame or named chapter. Enable include_pixels for exact before/after changes."""
        if offset < 0 or not 1 <= limit <= 200:
            raise ValueError("Invalid pagination")
        events = []
        current_chapter = None
        for event, _ in store.records(project, end_revision):
            if event["kind"] == "chapter":
                current_chapter = event["label"]
            if event["revision"] < start_revision or (frame and event.get("frame") != frame) or (chapter and current_chapter != chapter):
                continue
            if not include_pixels:
                event.pop("patches", None)
                event.pop("operations", None)
            events.append(event)
        return {"total": len(events), "events": events[offset:offset+limit],
                "next_offset": offset+limit if offset+limit < len(events) else None}

    @mcp.tool()
    def history_edit(project: str, action: Literal["undo", "redo", "chapter", "fork"],
                     expected_revision: int, request_id: str, label: str = "",
                     target: str | None = None) -> dict[str, Any]:
        """Append an undo, redo or chapter marker. Fork copies history through expected_revision into a new target project."""
        if action == "fork":
            if not target:
                raise ValueError("target is required for fork")
            return store.fork(project, expected_revision, target)
        return store.edit(project, expected_revision, request_id, action, label or action, {})

    @mcp.tool()
    def animation_edit(project: str, expected_revision: int, request_id: str,
                       action: Literal["frame_add", "frame_update", "frame_order"],
                       name: str | None = None, copy_from: str | None = None, anchor: Point | None = None,
                       row: int | None = None, column: int | None = None,
                       duration_ms: int | None = None, frames: list[str] | None = None) -> dict[str, Any]:
        """Add or duplicate a pose, update anchor, atlas row/column and duration, or reorder all frames."""
        data = {k: v for k, v in dict(name=name, copy_from=copy_from, anchor=list(anchor) if anchor else None,
                row=row, column=column, duration_ms=duration_ms, frames=frames).items() if v is not None}
        return store.edit(project, expected_revision, request_id, action, action, data)

    @mcp.tool()
    def project_edit(project: str, expected_revision: int, request_id: str,
                     action: Literal["layer_add", "layer_order", "palette", "style", "origin", "origin_update", "import"],
                     data: dict, label: str = "") -> dict[str, Any]:
        """Edit project metadata. layer_add:{name}; layer_order:{layers}; palette:{colors}; style:{arbitrary style notes}; origin:{source,permission,approved}; origin_update:{index,permission,approved}; import:{file,frame,layer,permission} from workspace/imports at native dimensions."""
        return store.edit(project, expected_revision, request_id, action, label or action, data)

    @mcp.tool()
    def export(project: str, kind: Literal["png", "atlas", "package", "history", "replay", "mp4", "gif"],
               revision: int | None = None, frame: str | None = None, game_profile: bool = False,
               version: str = "0.1.0", license_text: str = "", start_revision: int = 0,
               fps: int = 30, seconds: float = 30, mode: Literal["timelapse", "protocol", "cut"] = "timelapse",
               size: tuple[int, int] = (1080, 1920), grid: bool = False, labels: bool = True,
               chapters: list[str] | None = None, animation_frames: list[str] | None = None,
               animation_seconds: float = 0, scale: int = 4) -> dict[str, Any]:
        """Export transparent PNG, atlas and manifest, sales ZIP, JSONL history, animated GIF, numbered recording frames or MP4. Replay uses integer scaling and can include a final animation loop. Package status is draft until license and origin details are provided."""
        options = {}
        if kind in ("atlas", "package"):
            options = dict(game_profile=game_profile, version=version, license_text=license_text)
        elif kind == "gif":
            options = dict(frames=animation_frames, scale=scale)
        elif kind in ("replay", "mp4"):
            if any(not 32 <= value <= 3840 for value in size):
                raise ValueError("Video dimensions must be 32..3840")
            options = dict(start_revision=start_revision, fps=fps, seconds=seconds, mode=mode,
                           size=size, grid=grid, labels=labels, chapters=chapters,
                           animation_frames=animation_frames, animation_seconds=animation_seconds)
        return export_project(store, project, revision, kind, frame, options)

    return mcp


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace", type=Path, default=Path.cwd() / "workspace")
    args = parser.parse_args()
    build_server(args.workspace).run(transport="stdio")


if __name__ == "__main__":
    main()
