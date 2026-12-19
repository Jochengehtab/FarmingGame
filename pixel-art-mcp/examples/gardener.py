"""Draw an original gardener through the real MCP protocol and export a making-of."""
import argparse
import asyncio
import json
from pathlib import Path
import sys

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


def polygon(color, *points):
    return {"op": "polygon", "color": color, "points": points}


def line(color, *points):
    return {"op": "line", "color": color, "points": points}


def pixel(color, x, y):
    return {"op": "pixel", "color": color, "at": [x, y]}


async def draw_demo(workspace, project):
    server = StdioServerParameters(command=sys.executable, args=["-m", "pixel_art_mcp.server", "--workspace", str(workspace)])
    async with stdio_client(server) as (read, write):
        async with ClientSession(read, write) as session:
            await session.initialize()
            async def call(tool, **args):
                result = await session.call_tool(tool, args)
                if result.isError:
                    raise RuntimeError(result.content[0].text)
                if result.structuredContent is not None:
                    return result.structuredContent
                return json.loads(result.content[0].text)

            info = await call("project_open", project=project, create=True, anchor=[16, 29])
            revision = info["revision"]
            async def edit(tool, **args):
                nonlocal revision
                result = await call(tool, project=project, expected_revision=revision, request_id=f"demo-{revision+1}", **args)
                revision = result["revision"]
                return result
            async def batch(label, operations, layer="base", frame="idle_front"):
                return await edit("draw_batch", frame=frame, layer=layer, label=label, operations=operations)

            await edit("history_edit", action="chapter", label="Silhouette")
            await batch("Boots and legs", [
                polygon("ink", (9, 21), (22, 21), (23, 28), (17, 28), (15, 25), (14, 28), (7, 28), (7, 26)),
                polygon("blueShade", (10, 21), (14, 23), (13, 26), (9, 26)),
                polygon("blueShade", (17, 22), (21, 22), (22, 26), (18, 26)),
                line("brown", (8, 27), (13, 27)), line("brown", (18, 27), (22, 27))])
            await batch("Jacket outline and sleeves", [
                polygon("ink", (10, 13), (20, 13), (24, 17), (25, 21), (21, 24), (10, 24), (5, 21), (6, 17)),
                polygon("blueShade", (10, 14), (20, 14), (23, 18), (21, 22), (10, 23), (7, 20), (8, 17)),
                polygon("blue", (10, 15), (19, 15), (21, 19), (19, 22), (11, 22)),
                polygon("skinShade", (6, 19), (8, 19), (9, 21), (7, 22)),
                polygon("skin", (23, 19), (24, 20), (23, 22), (21, 21))])
            await edit("history_edit", action="chapter", label="Face and hat")
            await batch("Head and hair", [
                polygon("ink", (10, 6), (19, 5), (23, 9), (23, 14), (19, 17), (12, 16), (8, 12), (8, 9)),
                polygon("brown", (10, 7), (19, 6), (22, 9), (21, 13), (19, 15), (10, 14), (9, 10)),
                polygon("skinShade", (12, 9), (20, 9), (21, 13), (18, 15), (13, 14), (11, 12)),
                polygon("skin", (13, 9), (19, 9), (20, 12), (18, 14), (13, 13)),
                line("skinLight", (13, 10), (16, 10)), pixel("ink", 14, 11), pixel("ink", 19, 11),
                line("skinShade", (16, 13), (17, 13))])
            await edit("project_edit", action="layer_add", data={"name": "hat"})
            await batch("Straw hat", [
                polygon("ink", (5, 8), (9, 6), (10, 3), (14, 1), (19, 2), (22, 6), (25, 7), (26, 9), (22, 10), (9, 10), (5, 9)),
                polygon("strawShade", (6, 8), (10, 7), (11, 4), (14, 2), (19, 3), (21, 7), (25, 8), (22, 9), (10, 9)),
                polygon("straw", (11, 6), (12, 4), (15, 3), (18, 4), (20, 6), (18, 7), (12, 7)),
                line("strawLight", (12, 5), (15, 3), (18, 4)), line("redShade", (10, 7), (20, 7)),
                line("strawLight", (7, 8), (12, 8), (16, 8))], "hat")
            preview = await session.call_tool("inspect", {"project": project, "frame": "idle_front"})
            assert not preview.isError and any(item.type == "image" for item in preview.content)
            await edit("history_edit", action="chapter", label="Details and correction")
            await batch("Extend brim to balance silhouette", [line("ink", (25, 8), (27, 8), (27, 9), (24, 10)),
                line("strawShade", (25, 8), (26, 9)), pixel("strawLight", 24, 8)], "hat")
            await batch("Red neckerchief and bib", [
                polygon("redShade", (10, 14), (15, 16), (20, 14), (19, 17), (16, 18), (13, 16)),
                line("red", (11, 14), (15, 16), (19, 15)),
                line("blueLight", (11, 18), (11, 21)), line("blueLight", (19, 18), (19, 21)),
                line("ink", (11, 22), (19, 22)), pixel("strawLight", 12, 18), pixel("strawLight", 18, 18),
                line("skinLight", (7, 20), (8, 20)), pixel("skinLight", 23, 20)])
            await edit("history_edit", action="chapter", label="Walk poses")
            for i, shift in enumerate((-1, 1), start=1):
                name = f"walk_{i}"
                await edit("animation_edit", action="frame_add", name=name, copy_from="idle_front", column=i, duration_ms=160)
                await batch("Shift boots for walk pose", [
                    *[ {"op": "erase", "at": [x, y]} for y in range(25, 29) for x in range(7, 24)],
                    polygon("ink", (9, 23), (14, 23), (13+shift, 27), (8+shift, 28), (7+shift, 27)),
                    polygon("ink", (17, 23), (21, 23), (23-shift, 27), (22-shift, 28), (17-shift, 27)),
                    line("brown", (8+shift, 27), (12+shift, 27)), line("brown", (18-shift, 27), (22-shift, 27))], frame=name)
            results = {}
            for kind in ("png", "atlas", "history", "package", "mp4"):
                options = {"seconds": 30, "fps": 30, "size": [1080, 1920], "animation_seconds": 4,
                           "animation_frames": ["walk_1", "idle_front", "walk_2", "idle_front"]} if kind == "mp4" else {}
                results[kind] = await call("export", project=project, kind=kind, **options)
            print(json.dumps(results, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace", type=Path, default=Path("workspace"))
    parser.add_argument("--project", default="gardener")
    args = parser.parse_args()
    asyncio.run(draw_demo(args.workspace.resolve(), args.project))
