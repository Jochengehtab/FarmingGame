"""Draw an original farmer with idle, walk and wave clips through MCP."""
import argparse
import asyncio
import base64
import json
from pathlib import Path
import sys

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

from gardener import line, pixel, polygon


def layer(name, operations):
    return {"layer": name, "operations": operations}


def clear():
    return {"op": "erase_rect", "points": [[0, 0], [31, 31]]}


def translate(dy):
    return {"op": "translate", "region": [0, 1, 32, 29], "offset": [0, dy]}


# Each pose specifies the hand-placed knee and boot positions on the pixel grid.
def legs(back, front, bob=0):
    operations = []
    for (kx, ky, bx, by), shade, light in ((back, "blueShade", "blue"), (front, "blue", "blueLight")):
        hip = 15 if shade == "blueShade" else 18
        operations.extend([
            polygon("ink", (hip-3, 21+bob), (hip+3, 21+bob), (kx+2, ky),
                    (bx+2, by-2), (bx+3, by), (bx+2, by+1), (bx-3, by+1),
                    (bx-4, by-1), (kx-2, ky), (hip-3, 23+bob)),
            polygon(shade, (hip-2, 22+bob), (hip+2, 22+bob), (kx+1, ky),
                    (bx+1, by-2), (bx-2, by-2), (kx-1, ky)),
            line(light, (hip, 23+bob), (kx, ky)),
            line("brown", (bx-2, by-1), (bx+1, by-1), (bx+2, by)),
            line("strawShade", (bx-2, by), (bx, by)),
        ])
    return operations


def arm(shoulder, elbow, hand, dark=False):
    sx, sy = shoulder
    ex, ey = elbow
    hx, hy = hand
    sleeve = "blueShade" if dark else "blue"
    return [polygon("ink", (sx-2, sy-2), (sx+2, sy-2), (ex+2, ey-1),
                    (hx+1, hy-1), (hx+2, hy+1), (hx, hy+2), (hx-2, hy+1),
                    (ex-2, ey+1), (sx-2, sy+2)),
            line(sleeve, (sx, sy), (ex, ey)),
            line("skinShade", (ex, ey), (hx, hy)),
            pixel("skin", hx, hy), pixel("skinLight", hx, hy-1)]


def base_drawings():
    return [
        layer("base", legs((13, 25, 12, 27), (18, 25, 19, 27))),
        layer("back_arm", arm((12, 16), (10, 19), (11, 22), True)),
        layer("body", [
            polygon("ink", (12, 12), (19, 12), (22, 15), (22, 22), (19, 24),
                    (11, 24), (9, 21), (10, 15)),
            polygon("blueShade", (12, 13), (19, 13), (21, 16), (21, 22), (19, 23), (12, 23), (10, 21), (11, 16)),
            polygon("blue", (13, 15), (19, 15), (20, 19), (19, 22), (12, 22), (11, 20)),
            line("blueLight", (13, 16), (13, 21)), line("blueLight", (18, 16), (18, 18)),
            pixel("strawLight", 13, 17), pixel("strawLight", 18, 17),
            line("ink", (12, 22), (19, 22)),
            polygon("redShade", (12, 13), (18, 15), (21, 13), (20, 16), (17, 18), (15, 16), (11, 15)),
            line("red", (12, 14), (16, 16), (19, 15)),
        ]),
        layer("head", [
            polygon("ink", (11, 5), (18, 4), (22, 7), (23, 10), (25, 11), (23, 13),
                    (21, 15), (15, 15), (10, 12), (9, 9)),
            polygon("brown", (11, 6), (19, 5), (22, 8), (20, 10), (19, 14), (14, 14), (11, 12), (10, 9)),
            polygon("skinShade", (15, 7), (21, 8), (22, 10), (24, 11), (22, 12), (21, 14), (16, 14), (13, 11)),
            polygon("skin", (15, 8), (20, 8), (21, 10), (23, 11), (21, 12), (19, 13), (15, 12)),
            line("skinLight", (16, 9), (19, 9)), pixel("ink", 20, 10),
            line("skinShade", (20, 12), (21, 12)), pixel("skinLight", 14, 10),
        ]),
        layer("hat", [
            polygon("ink", (5, 7), (10, 5), (11, 3), (15, 1), (20, 2), (22, 5),
                    (27, 7), (27, 9), (23, 10), (10, 9), (5, 8)),
            polygon("strawShade", (6, 7), (11, 6), (12, 4), (15, 2), (20, 3), (21, 6),
                    (26, 7), (26, 8), (23, 9), (10, 8)),
            polygon("straw", (12, 5), (13, 4), (16, 3), (19, 4), (20, 6), (13, 6)),
            line("strawLight", (12, 5), (15, 3), (18, 3)),
            line("redShade", (11, 6), (20, 7)), line("strawLight", (7, 7), (10, 7), (13, 8)),
            line("strawLight", (22, 8), (25, 8)),
        ]),
        layer("front_arm", arm((20, 17), (21, 20), (22, 22))),
    ]


def walk_frames():
    # Contact, down, passing, contact, down, passing. Coordinates are explicit for each pose.
    poses = [
        ((11, 25, 8, 27), (21, 24, 23, 27), 0, (9, 21), (22, 20), (25, 20)),
        ((12, 26, 10, 26), (20, 25, 22, 27), 1, (10, 22), (22, 21), (24, 22)),
        ((15, 25, 14, 27), (19, 25, 18, 25), -1, (12, 21), (20, 19), (20, 22)),
        ((20, 24, 23, 27), (13, 25, 9, 27), 0, (16, 19), (18, 20), (15, 22)),
        ((20, 25, 22, 27), (13, 26, 11, 26), 1, (15, 20), (18, 21), (16, 23)),
        ((16, 25, 17, 25), (16, 25, 15, 27), -1, (12, 20), (20, 19), (22, 21)),
    ]
    frames = []
    for i, (back, front, bob, back_hand, front_elbow, front_hand) in enumerate(poses, 1):
        drawings = [layer("base", [clear(), *legs(back, front, bob)]),
                    layer("back_arm", [clear(), *arm((12, 16+bob), (back_hand[0]+1, 18+bob), back_hand, True)]),
                    layer("front_arm", [clear(), *arm((20, 17+bob), front_elbow, front_hand)])]
        if bob:
            drawings.extend(layer(name, [translate(bob)]) for name in ("body", "head", "hat"))
        frames.append({"name": f"walk_{i:02d}", "copy_from": "idle_front", "column": i,
                       "duration_ms": 100, "drawings": drawings})
    return frames


def wave_frames():
    poses = [((24, 17), (26, 14)), ((24, 14), (24, 10)),
             ((25, 13), (28, 11)), ((23, 14), (23, 10))]
    return [{"name": f"wave_{i:02d}", "copy_from": "idle_front", "row": 1, "column": i,
             "duration_ms": 130, "drawings": [layer("front_arm", [clear(), *arm((20, 17), elbow, hand)])]}
            for i, (elbow, hand) in enumerate(poses, 1)]


async def draw_demo(workspace, project):
    server = StdioServerParameters(command=sys.executable,
                                   args=["-m", "pixel_art_mcp.server", "--workspace", str(workspace)])
    async with stdio_client(server) as (read, write):
        async with ClientSession(read, write) as session:
            await session.initialize()
            async def call(tool, **args):
                result = await session.call_tool(tool, {"project": project, **args})
                if result.isError:
                    raise RuntimeError(result.content[0].text)
                if tool == "inspect":
                    return result
                return result.structuredContent if result.structuredContent is not None else result

            info = await call("project_open", create=True, anchor=[16, 29])
            revision = info["revision"]
            async def edit(tool, **args):
                nonlocal revision
                result = await call(tool, expected_revision=revision, request_id=f"animation-{revision+1}", **args)
                revision = result["revision"]
                return result
            async def clip(name, names, playback="loop", durations=None):
                steps = [{"frame": frame, **({"duration_ms": durations[i]} if durations else {})}
                         for i, frame in enumerate(names)]
                await edit("animation_edit", action="clip_set", name=name, steps=steps, playback=playback)

            await edit("history_edit", action="chapter", label="Character construction")
            for name in ("back_arm", "body", "head", "hat", "front_arm"):
                await edit("project_edit", action="layer_add", data={"name": name})
            await edit("animation_batch", label="Draw body parts", frames=[{"name": "idle_front", "create": False,
                       "duration_ms": 500, "drawings": base_drawings()}])
            await edit("history_edit", action="chapter", label="Breathing and blink")
            await edit("animation_batch", label="Idle poses", frames=[
                {"name": "idle_breathe", "copy_from": "idle_front", "row": 2, "column": 1, "duration_ms": 400,
                 "drawings": [layer(name, [translate(-1)]) for name in ("body", "head", "hat", "front_arm", "back_arm")]},
                {"name": "idle_blink", "copy_from": "idle_front", "row": 2, "column": 2, "duration_ms": 90,
                 "drawings": [layer("head", [line("skinShade", (19, 10), (21, 10))])]},
            ])
            await clip("idle", ["idle_front", "idle_breathe", "idle_front", "idle_blink"], durations=[500, 400, 500, 90])
            await edit("history_edit", action="chapter", label="Walk cycle")
            await edit("animation_batch", label="Draw six walk poses", frames=walk_frames())
            await clip("walk", [f"walk_{i:02d}" for i in range(1, 7)])
            await edit("history_edit", action="chapter", label="Wave gesture")
            await edit("animation_batch", label="Draw raised arm poses", frames=wave_frames())
            await clip("wave", ["idle_front", "wave_01", "wave_02", "wave_03", "wave_04", "wave_03", "wave_02", "wave_01", "idle_front"], "once")
            results = {}
            for name in ("idle", "walk", "wave"):
                preview = await call("inspect", mode="animation", clip=name)
                report = json.loads(preview.content[0].text)
                assert report["duration_ms"] > 0 and all(step["relative_bounds"] for step in report["steps"])
                results[name] = {}
                for kind in ("gif", "apng", "atlas"):
                    results[name][kind] = await call("export", kind=kind, clip=name, scale=10)
                folder = Path(results[name]["atlas"]["directory"])
                (folder / "contact-sheet.png").write_bytes(base64.b64decode(preview.content[1].data))
            results["package"] = await call("export", kind="package")
            results["history"] = await call("export", kind="history")
            results["recording"] = await call("export", kind="mp4", clip="walk", seconds=18, fps=30,
                                              size=[720, 1280], animation_seconds=3)
            print(json.dumps(results, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace", type=Path, default=Path("workspace"))
    parser.add_argument("--project", default="animated-farmer")
    args = parser.parse_args()
    asyncio.run(draw_demo(args.workspace.resolve(), args.project))
