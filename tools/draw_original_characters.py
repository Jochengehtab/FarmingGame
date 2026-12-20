#!/usr/bin/env python3
"""Draw FarmingGame's original collection through the Pixel Art MCP server."""
import argparse
import asyncio
import base64
import gzip
import json
from pathlib import Path
import shutil
import sqlite3
import sys
import tempfile

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

from character_art import DESIGNS, DIRECTIONS, PALETTE, land_pose, swim_pose

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_WORKSPACE = ROOT / "pixel-art-mcp" / "workspace"


def frame(name, row, column, duration, drawings, create=True):
    return {"name": name, "create": create, "row": row, "column": column, "duration_ms": duration,
            "drawings": [{"layer": layer, "operations": ops} for layer, ops in drawings]}


def archive_project(workspace, project, destination):
    """Use SQLite's backup API so the editable history is a consistent file."""
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp_dir:
        backup = Path(temp_dir) / "project.sqlite3"
        with sqlite3.connect(workspace / (project+".sqlite3")) as source, sqlite3.connect(backup) as target:
            source.backup(target)
        with backup.open("rb") as source, destination.open("wb") as raw:
            with gzip.GzipFile(filename="", mode="wb", fileobj=raw, mtime=0) as compressed:
                shutil.copyfileobj(source, compressed)


async def draw_project(session, design, profile, args):
    project = f"original-{design.name}-{profile}-{args.run}"
    revision = 0

    async def call(tool, **params):
        result = await session.call_tool(tool, {"project": project, **params})
        if result.isError:
            raise RuntimeError(f"{project} / {tool}: {result.content[0].text}")
        return result.structuredContent if tool != "inspect" else result

    async def edit(tool, **params):
        nonlocal revision
        result = await call(tool, expected_revision=revision, request_id=f"draw-{revision+1}", **params)
        revision = result["revision"]
        return result

    async def chapter(label):
        await edit("history_edit", action="chapter", label=label)

    async def clip(name, names, playback="loop"):
        await edit("animation_edit", action="clip_set", name=name, playback=playback,
                   steps=[{"frame": name} for name in names])

    await call("project_open", create=True, profile=profile, palette=PALETTE, frame="idle_front")
    for layer in ("head", "foreground", "cracks") if design.name == "marshal" else ("head", "foreground"):
        await edit("project_edit", action="layer_add", data={"name":layer})
    await edit("project_edit", action="style", data={"collection":"FarmingGame original flower folk",
               "design":design.name,"native_grid":32,"light":"upper left",
               "source":"Hand-plotted coordinates in tools/character_art.py"})
    await edit("project_edit", action="origin", data={"source":"Original hand-plotted plant folk, inspired by the user-supplied pixel style",
               "permission":"Original artwork created for this project; final commercial release review pending", "approved":False})
    if design.name in ("hero", "marshal"):
        await edit("project_edit", action="origin", data={"source":"assets/character1_idle.png",
                   "permission":"User confirmed ownership of the original character artwork and requested exact reuse", "approved":True})
    for row, direction in enumerate(DIRECTIONS):
        await chapter(f"{design.name}: {direction.replace('_',' ')} - {profile}")
        poses=[]
        idle=f"idle_{direction}"
        if profile == "land":
            poses.append(frame(idle,row,0,500,land_pose(design,row,"idle"),create=row!=0))
            walk=[f"walk_{direction}_{i+1}" for i in range(6)]
            attack=[f"attack_{direction}_{i+1}" for i in range(6)]
            poses.extend(frame(name,row,i+1,63 if design.name == "hero" else 100,
                               land_pose(design,row,"walk",i)) for i,name in enumerate(walk))
            poses.extend(frame(name,row,i+7,63,land_pose(design,row,"attack",i)) for i,name in enumerate(attack))
            await edit("animation_batch", label=f"Draw {direction} idle, six walk poses and six attack poses", frames=poses)
            await clip(f"idle_{direction}",[idle])
            await clip(f"walk_{direction}",walk)
            await clip(f"attack_{direction}",attack,"once")
        else:
            poses.append(frame(idle,row,0,500,swim_pose(design,row,0),create=row!=0))
            swim=[f"swim_{direction}_{i+1}" for i in range(6)]
            poses.extend(frame(name,row,i+1,125,swim_pose(design,row,i+1)) for i,name in enumerate(swim))
            await edit("animation_batch",label=f"Draw {direction} float, reach, catch, pull, exit, recovery and glide",frames=poses)
            await clip(f"idle_{direction}",[idle])
            await clip(f"swim_{direction}",swim)
        print(f"{project}: {direction} drawn (revision {revision})",flush=True)
    if profile=="land" and design.spin:
        await chapter(f"{design.name}: full spin")
        poses=[]
        for i,(direction,mirror) in enumerate(((0,False),(1,False),(3,False),(4,False),(3,True),(1,True))):
            poses.append(frame(f"spin_{i+1}",5,7+i,142,land_pose(design,direction,"attack",i,mirror)))
        await edit("animation_batch",label="Draw six turning attack poses",frames=poses)
        await clip("spin",[f"spin_{i+1}" for i in range(6)],"once")
    result=await call("export",kind="package",game_profile=True)
    package=Path(result["directory"])
    preview=args.workspace/"original-character-previews"/args.run/design.name
    preview.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(package/"sprites.png",preview/f"{profile}-atlas.png")
    # Native frame PNGs, named animation metadata and draft ZIP are in package.
    names=("walk_left","attack_front_left","spin") if profile=="land" and design.spin else (("walk_left","attack_front_left") if profile=="land" else ("swim_left","swim_front"))
    for name in names:
        gif=await call("export",kind="gif",clip=name,scale=6)
        shutil.copyfile(Path(gif["directory"])/"animation.gif",preview/(name+".gif"))
        inspection=await call("inspect",mode="animation",clip=name,scale=4)
        image=next(item for item in inspection.content if item.type=="image")
        (preview/(name+".png")).write_bytes(base64.b64decode(image.data))
    archive_project(args.workspace,project,args.sources/f"{design.name}-{profile}.sqlite3.gz")
    print(f"{project}: completed revision {revision}, package {package}",flush=True)


async def main(args):
    server=StdioServerParameters(command=sys.executable,args=["-m","pixel_art_mcp.server","--workspace",str(args.workspace)])
    async with stdio_client(server) as (read,write):
        async with ClientSession(read,write) as session:
            await session.initialize()
            for design in DESIGNS:
                if design.name in args.roles:
                    for profile in ("land","swim"):
                        await draw_project(session,design,profile,args)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace",type=Path,default=DEFAULT_WORKSPACE)
    parser.add_argument("--sources",type=Path,default=ROOT/"art"/"characters")
    parser.add_argument("--roles",nargs="+",choices=[d.name for d in DESIGNS],default=[d.name for d in DESIGNS])
    parser.add_argument("--run",default="plant-v1",help="Unique MCP project suffix for a new drawing run")
    args=parser.parse_args()
    args.workspace=args.workspace.resolve()
    args.sources=args.sources.resolve()
    asyncio.run(main(args))
