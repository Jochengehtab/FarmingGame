#!/usr/bin/env python3
"""Hand-draw new game units through pixelart MCP and preserve the original hero pair."""
import argparse
import base64
import gzip
from html import escape
import json
from pathlib import Path
import shutil
import sqlite3
import string
import subprocess
import tempfile

from PIL import Image

from export_original_characters import ROOT, ROLES, SPIN, DIRECTIONS, load_project, poses_for
from pixelart_unit_designs import UNITS
from pixelart_unit_rig import build_rigged_unit

PROJECTS = ROOT / "art" / "pixelart"
SOURCES = ROOT / "art" / "characters"
SYMBOLS = string.ascii_uppercase + string.ascii_lowercase + string.digits


def platform_path(path, command):
    if command.lower().endswith(".exe") and shutil.which("wslpath"):
        return subprocess.check_output(["wslpath", "-w", str(path)], text=True).strip()
    return str(path)


class Pixelart:
    def __init__(self, workspace):
        config = json.loads(subprocess.check_output(["codex", "mcp", "get", "pixelart", "--json"], text=True))
        transport = config["transport"]
        command = transport["command"]
        self.process = subprocess.Popen(
            [command, transport["args"][0], platform_path(workspace, command)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8", bufsize=1)
        self.workspace = workspace
        self.request = 0
        self.rpc("initialize", {"protocolVersion": "2025-11-25", "capabilities": {},
                                "clientInfo": {"name": "FarmingGame Python sprite pipeline", "version": "1.0"}})
        self.send({"jsonrpc": "2.0", "method": "notifications/initialized"})
        recording=workspace/"recording.jsonl"
        archive=workspace/"recording.jsonl.gz"
        if not recording.exists() and archive.is_file():
            with gzip.open(archive,"rb") as source, recording.open("wb") as target:
                shutil.copyfileobj(source,target)
        self.recording = recording.open("a", encoding="utf-8")

    def send(self, message):
        self.process.stdin.write(json.dumps(message, separators=(",",":"))+"\n")
        self.process.stdin.flush()

    def rpc(self, method, params):
        self.request += 1
        self.send({"jsonrpc": "2.0", "id": self.request, "method":method, "params":params})
        while True:
            line = self.process.stdout.readline()
            if not line:
                raise RuntimeError("pixelart MCP closed its connection")
            reply = json.loads(line)
            if reply.get("id") == self.request:
                if "error" in reply:
                    raise RuntimeError(reply["error"])
                return reply["result"]

    def call(self, tool, **params):
        result = self.rpc("tools/call", {"name":tool, "arguments":params})
        data = json.loads(result["content"][0]["text"])
        if result.get("isError"):
            raise RuntimeError(f"{tool} {params.get('project')} {params.get('animation')}: {data}")
        if tool in ("create_project","draw","animate","compose_scene","rig","gait","save_pose","pose_plan","retarget","transition","edit","compress","undo"):
            self.recording.write(json.dumps({"tool":tool,"arguments":params},separators=(",",":"))+"\n")
            self.recording.flush()
        return data, [base64.b64decode(item["data"]) for item in result["content"] if item["type"]=="image"]

    def close(self):
        self.recording.close()
        self.process.stdin.close()
        self.process.wait(timeout=20)


def clips(role, profile):
    for row,direction in enumerate(DIRECTIONS):
        yield f"idle_{direction}", [(row,0,500,"idle",0,False)]
        if profile=="land":
            yield f"walk_{direction}", [(row,i+1,63 if role=="hero" else 100,"walk",i,False) for i in range(6)]
            yield f"attack_{direction}", [(row,i+7,63,"attack",i,False) for i in range(6)]
        else:
            yield f"swim_{direction}", [(row,i+1,125,"swim",i+1,False) for i in range(6)]
    if profile=="land" and role in SPIN:
        turns=((0,False),(1,False),(3,False),(4,False),(3,True),(1,True))
        yield "spin", [(5,i+7,142,"attack",direction,mirror) for i,(direction,mirror) in enumerate(turns)]


def durations(items):
    # MCP durations are multiples of 10 ms. Cumulative rounding avoids timing drift.
    total=0
    previous=0
    result=[]
    for item in items:
        total+=item[2]
        rounded=((total+5)//10)*10
        result.append(rounded-previous)
        previous=rounded
    return result


def create(mcp, project, size, palette, layers):
    path=mcp.workspace/(project+".json")
    if path.exists():
        if layers:
            mcp.call("draw",project=project,layers=layers,palette=palette,replace=True)
    else:
        mcp.call("create_project",project=project,width=size,height=size,palette=palette,
                 **({"layers":layers} if layers else {}))


def animate(mcp, project, name, size, items, layers):
    clear=f"box - 0 0 {size} {size}"
    mcp.call("animate",project=project,animation=name,durations=durations(items),replace=True,
             layerCels={layer:{str(i):[clear,*ops] for i,ops in enumerate(frames)}
                        for layer,frames in layers.items()})


def new_unit(mcp, design, profile):
    return build_rigged_unit(mcp,design,profile,create,clips,durations)


def grid_ops(pixels, symbols, size):
    rows=["".join(symbols.get(color,".") for color in pixels[y*size:(y+1)*size]) for y in range(size)]
    occupied=[(x,y) for y,row in enumerate(rows) for x,char in enumerate(row) if char!="."]
    if not occupied:
        return []
    x1=min(p[0] for p in occupied); x2=max(p[0] for p in occupied)+1
    y1=min(p[1] for p in occupied); y2=max(p[1] for p in occupied)+1
    return [f"grid {x1} {y1} "+"/".join(row[x1:x2] for row in rows[y1:y2])]


def hero_projects(mcp, role, profile):
    size=64 if profile=="land" else 32
    state=load_project(SOURCES/f"{role}-{profile}.sqlite3.gz")
    frames,palette,cracks=poses_for(state,role,profile)
    # The owned hero artwork has more than 62 exact RGB values. Each palette
    # page is a disjoint set of pixels. Compose the pages in the MCP scene at
    # the same coordinates, preserving every pixel without quantization.
    rgba={slot:[palette[key] for key in values] for slot,values in frames.items()}
    colors=sorted({color for pixels in rgba.values() for color in pixels if color[3]})
    project=f"{role}-{profile}"
    pages=[]
    for start in range(0,len(colors),len(SYMBOLS)):
        symbols=dict(zip(colors[start:start+len(SYMBOLS)],SYMBOLS))
        page=f"{project}-palette-{len(pages)+1}"
        pages.append(page)
        page_palette={key:bytes(color[:3]).hex() for color,key in symbols.items()}
        create(mcp,page,size,page_palette,[{"name":"pixels","ops":grid_ops(rgba[(0,0)],symbols,size)}])
        for name,items in clips(role,profile):
            animate(mcp,page,name,size,items,{"pixels":[grid_ops(rgba[item[:2]],symbols,size) for item in items]})
    crack_project=None
    if cracks:
        crack_project=f"{project}-cracks"
        crack_pixels={slot:[palette[key] for key in values] for slot,values in cracks.items()}
        crack_colors=sorted({color for pixels in crack_pixels.values() for color in pixels if color[3]})
        assert len(crack_colors)<=len(SYMBOLS)
        symbols=dict(zip(crack_colors,SYMBOLS))
        create(mcp,crack_project,size,{key:bytes(color[:3]).hex() for color,key in symbols.items()},
               [{"name":"cracks","ops":grid_ops(crack_pixels[(0,0)],symbols,size)}])
        for name,items in clips(role,profile):
            animate(mcp,crack_project,name,size,items,{"cracks":[grid_ops(crack_pixels[item[:2]],symbols,size) for item in items]})
    create(mcp,project,size,{"I":"20202b"},[])
    for name,items in clips(role,profile):
        actors=[{"project":page,"animation":name,"x":0,"y":0} for page in pages]
        mcp.call("compose_scene",project=project,animation=name,durations=durations(items),actors=actors)
        if crack_project:
            mcp.call("compose_scene",project=project,animation="cracked_"+name,durations=durations(items),
                     actors=actors+[{"project":crack_project,"animation":name,"x":0,"y":0}])
    return project, rgba, {slot:[palette[key] for key in values] for slot,values in cracks.items()}


def export_clips(mcp, project, names, verify_rig=False):
    # Complete the MCP review in the same session, then export its native PNGs
    # and offline HTML player. Python packages those exact pixel buffers.
    for start in range(0,len(names),4):
        group=names[start:start+4]
        report,images=mcp.call("review",project=project,animations=group,scale=3)
        for name in group:
            data=report[name]
            if data.get("empty") or data.get("clipped"):
                raise ValueError(f"{project}/{name}: empty or clipped frames {data}")
        previews=mcp.workspace/"reviews"/project
        previews.mkdir(parents=True,exist_ok=True)
        for name in group:
            data=report[name]
            (previews/(name+"-analysis.json")).write_text(json.dumps(data,indent=2)+"\n",encoding="utf-8")
            if verify_rig:
                motion=data.get("motion",{})
                expected={"near_arm","far_arm"}
                if project.endswith("-land"):
                    expected.update(("near_leg","far_leg"))
                limbs=motion.get("limbs",{})
                if set(limbs)!=expected:
                    raise ValueError(f"{project}/{name}: missing active rig limbs")
                errors={limb:{key:values for key,values in checks.items()
                              if values and key not in ("contacts","occluded","hidden")}
                        for limb,checks in limbs.items()}
                errors={limb:checks for limb,checks in errors.items() if checks}
                if errors or motion.get("boneLimits") or motion.get("airborne"):
                    raise ValueError(f"{project}/{name}: motion errors {errors}, "
                                     f"bone limits {motion.get('boneLimits')}, airborne {motion.get('airborne')}")
                if not name.startswith("idle_"):
                    _,trails=mcp.call("motion_trails",project=project,animation=name,
                                      limbs=list(limbs),points=["joint","end"],space="scene")
                    (previews/(name+"-motion-trails.png")).write_bytes(trails[0])
        sheets=iter(images)
        for name in group:
            for kind in report[name]["images"]:
                suffix="" if kind=="normal" else "-"+kind
                (previews/(name+suffix+".png")).write_bytes(next(sheets))
    results,_=mcp.call("export",project=project,animations=names)
    folders={}
    for result in results:
        path=result["path"]
        if shutil.which("wslpath") and len(path)>2 and path[1]==":":
            path=subprocess.check_output(["wslpath","-u",path],text=True).strip()
        folders[result["animation"]]=Path(path)
    manifest=mcp.workspace/"exports"/project/"latest.json"
    manifest.write_text(json.dumps({name:str(path.relative_to(manifest.parent)) for name,path in folders.items()},indent=2)+"\n",encoding="utf-8")
    return folders


def read_clip(folder, name, count):
    result=[]
    for i in range(count):
        with Image.open(folder[name]/"frames"/f"{i:03}.png") as image:
            data=image.convert("RGBA").tobytes()
            result.append(list(zip(data[::4],data[1::4],data[2::4],data[3::4])))
    return result


def archive_unit(role, profile, folder, sources, crack_folder=None):
    size=64 if profile=="land" else 32
    state={"format":1,"width":size,"height":size,"profile":profile,
           "anchor":[size//2,56 if profile=="land" else 28],
           "palette":{"_":"#00000000"},"layers":["base"],"frames":{},"animations":{},
           "origins":[{"source":f"Original hand-plotted pixelart project {role}-{profile}",
                       "permission":"Original artwork drawn for FarmingGame","approved":False}],
           "style":{"source":"tools/pixelart_unit_designs.py","project":f"{role}-{profile}"}}
    if role in ("hero","marshal"):
        state["origins"]=load_project(SOURCES/f"{role}-{profile}.sqlite3.gz")["origins"]
    if crack_folder:
        state["layers"].append("cracks")

    def color_keys(pixels):
        keys=[]
        for color in pixels:
            key="_" if not color[3] else "pixelart_"+bytes(color[:3]).hex()
            if color[3] not in (0,255):
                raise ValueError(f"{role}/{profile} has partially transparent pixels")
            if key not in state["palette"]:
                state["palette"][key]="#"+bytes(color[:3]).hex()
            keys.append(key)
        return keys

    with tempfile.TemporaryDirectory() as temp:
        database=Path(temp)/"source.sqlite3"
        with sqlite3.connect(database) as db:
            db.execute("CREATE TABLE events (revision INTEGER PRIMARY KEY, event TEXT, state TEXT)")
            for revision,(name,items) in enumerate(clips(role,profile)):
                steps=[]
                crack_images=read_clip(crack_folder,name,len(items)) if crack_folder else []
                for i,(item,pixels) in enumerate(zip(items,read_clip(folder,name,len(items)))):
                    row,column,ms,*_=item
                    frame=name if len(items)==1 else f"{name}_{i+1}"
                    layers={"base":color_keys(pixels)}
                    if crack_folder:
                        layers["cracks"]=color_keys(crack_images[i])
                    state["frames"][frame]={"name":frame,"row":row,"column":column,"duration_ms":ms,
                                           "anchor":state["anchor"],"pixels":layers}
                    steps.append({"frame":frame})
                state["animations"][name]={"steps":steps,"playback":"once" if name.startswith(("attack","spin")) else "loop"}
                db.execute("INSERT INTO events VALUES (?,?,?)",(revision,json.dumps({"kind":"mcp_export","clip":name}),json.dumps(state)))
            poses_for(state,role,profile)
        sources.mkdir(parents=True,exist_ok=True)
        destination=sources/f"{role}-{profile}.sqlite3.gz"
        temporary=destination.with_suffix(".tmp")
        with database.open("rb") as src, temporary.open("wb") as raw:
            with gzip.GzipFile(filename="",mode="wb",fileobj=raw,mtime=0) as zipped:
                shutil.copyfileobj(src,zipped)
        temporary.replace(destination)


def verify_hero(role, profile, folder, expected, cracks):
    for name,items in clips(role,profile):
        for item,actual in zip(items,read_clip(folder,name,len(items))):
            if actual!=expected[item[:2]]:
                raise ValueError(f"{role}/{profile}/{name}: the original pixels changed")
        if cracks:
            for item,actual in zip(items,read_clip(folder,"cracked_"+name,len(items))):
                original=expected[item[:2]]
                overlay=cracks[item[:2]]
                if actual!=[b if b[3] else a for a,b in zip(original,overlay)]:
                    raise ValueError(f"{role}/{profile}/{name}: the original cracks changed")


def write_gallery(workspace):
    exports=workspace/"exports"
    rows=[]
    for role in ROLES:
        links=[]
        for profile in ("land","swim"):
            project=f"{role}-{profile}"
            manifest=exports/project/"latest.json"
            if not manifest.is_file():
                continue
            paths=json.loads(manifest.read_text(encoding="utf-8"))
            for name in ("idle_front","walk_left","attack_left","spin","swim_left","cracked_attack_left"):
                if name in paths:
                    target=escape(f"{project}/{paths[name]}",quote=True)
                    links.append(f'<a href="{target}/index.html"><img src="{target}/animation.gif" alt="{name}"><span>{name}</span></a>')
        if links:
            rows.append(f'<section><h2>{escape(role)}</h2><div>{"".join(links)}</div></section>')
    (exports/"index.html").write_text(
        '<!doctype html><html lang="de"><meta charset="utf-8"><title>FarmingGame Figuren</title>'
        '<style>body{background:#20252b;color:#f5f2e7;font:16px system-ui,sans-serif;margin:24px}'
        'h1{font-size:24px}section{border-top:1px solid #49534e;padding:12px 0}'
        'section div{display:flex;flex-wrap:wrap;gap:12px}a{display:grid;text-align:center;color:#e5e3d6;text-decoration:none}'
        'img{width:192px;height:192px;object-fit:contain;image-rendering:pixelated;background:#3a5043;border-radius:6px}'
        'span{font-size:12px;padding:5px}</style><h1>FarmingGame · Figuren und Animationen</h1>'
        + "".join(rows) + '</html>', encoding="utf-8")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--workspace",type=Path,default=PROJECTS)
    parser.add_argument("--sources",type=Path,default=SOURCES)
    parser.add_argument("--roles",nargs="+",choices=ROLES,default=ROLES)
    parser.add_argument("--profiles",nargs="+",choices=("land","swim"),default=("land","swim"))
    parser.add_argument("--export-only",action="store_true",help="Review and package the current editable MCP projects")
    args=parser.parse_args()
    args.workspace=args.workspace.resolve()
    args.workspace.mkdir(parents=True,exist_ok=True)
    mcp=Pixelart(args.workspace)
    try:
        for role in ROLES:
            if role not in args.roles:
                continue
            for profile in args.profiles:
                names=[name for name,_ in clips(role,profile)]
                if args.export_only:
                    project=f"{role}-{profile}"
                    if role=="marshal":
                        names += ["cracked_"+name for name in names]
                    folder=export_clips(mcp,project,names)
                    crack_folder=export_clips(mcp,project+"-cracks",[name for name,_ in clips(role,profile)]) if role=="marshal" else None
                    archive_unit(role,profile,folder,args.sources,crack_folder)
                elif role in ("hero","marshal"):
                    project,expected,cracks=hero_projects(mcp,role,profile)
                    if cracks:
                        names += ["cracked_"+name for name in names]
                    folder=export_clips(mcp,project,names)
                    verify_hero(role,profile,folder,expected,cracks)
                else:
                    project=new_unit(mcp,next(unit for unit in UNITS if unit.name==role),profile)
                    folder=export_clips(mcp,project,names,verify_rig=True)
                    archive_unit(role,profile,folder,args.sources)
                print(f"{project}: {len(names)} reviewed and exported clips",flush=True)
    finally:
        mcp.close()
    write_gallery(args.workspace)


if __name__=="__main__":
    main()
