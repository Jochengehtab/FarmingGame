#!/usr/bin/env python3
"""Repack the supplied hand-drawn MCP projects and animation sheets for the game."""
import argparse
import json
import math
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "art" / "figure_pack"
PROJECTS = ROOT / "art" / "pixelart"
ASSETS = ROOT / "assets"
ROLES = ("hero", "worker", "blade", "shield", "spark", "guard", "archer", "enemy_worker", "marshal")
DIRECTIONS = ("front", "front_left", "left", "back_left", "back")
GESTURES = ("special", "habit", "breath", "look", "shift")


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def read_png(source):
    """Read the lossless RGBA or indexed PNGs supplied with the figure pack."""
    data = source.read_bytes() if isinstance(source, Path) else source
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("Invalid PNG")
    pos, chunks, palette, transparency = 8, [], b"", b""
    while pos < len(data):
        length, kind = struct.unpack_from(">I4s", data, pos)
        content = data[pos+8:pos+8+length]
        if kind == b"IHDR":
            w,h,depth,color,_,_,interlaced=struct.unpack(">IIBBBBB",content)
        elif kind == b"PLTE":
            palette=content
        elif kind == b"tRNS":
            transparency=content
        elif kind == b"IDAT":
            chunks.append(content)
        pos += length+12
    if depth!=8 or interlaced or color not in (2,3,6):
        raise ValueError(f"Unsupported package PNG format {depth}/{color}")
    channels={2:3,3:1,6:4}[color]
    stride=w*channels
    decoded=zlib.decompress(b"".join(chunks))
    previous=bytearray(stride)
    image=[]
    colors=[palette[i:i+3]+bytes((transparency[i//3] if i//3<len(transparency) else 255,))
            for i in range(0,len(palette),3)]
    for y in range(h):
        offset=y*(stride+1)
        mode=decoded[offset]
        row=bytearray(decoded[offset+1:offset+1+stride])
        if mode:
            for x in range(stride):
                a=row[x-channels] if x>=channels else 0
                b=previous[x]
                c=previous[x-channels] if x>=channels else 0
                if mode==1:
                    predictor=a
                elif mode==2:
                    predictor=b
                elif mode==3:
                    predictor=(a+b)//2
                elif mode==4:
                    p=a+b-c
                    pa,pb,pc=abs(p-a),abs(p-b),abs(p-c)
                    predictor=a if pa<=pb and pa<=pc else b if pb<=pc else c
                else:
                    raise ValueError(f"Unknown PNG filter {mode}")
                row[x]=(row[x]+predictor)&255
        previous=row
        if color==3:
            image.append(b"".join(colors[i] for i in row))
        elif color==2:
            image.append(b"".join(row[i:i+3]+b"\xff" for i in range(0,stride,3)))
        else:
            image.append(bytes(row))
    return w,h,image


def rgba_png(rows):
    # The existing Python PNG writer uses the same opaque RGBA format.
    def chunk(name, data):
        return struct.pack(">I",len(data))+name+data+struct.pack(">I",zlib.crc32(name+data)&0xffffffff)
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",len(rows[0])//4,len(rows),8,6,0,0,0))
            +chunk(b"IDAT",zlib.compress(b"".join(b"\0"+row for row in rows),9))+chunk(b"IEND",b""))


def extract(image, x, y, w, h):
    width,height,rows=image
    if x<0 or y<0 or x+w>width or y+h>height:
        raise ValueError(f"Frame outside supplied sheet: {x},{y},{w},{h}")
    return [row[x*4:(x+w)*4] for row in rows[y:y+h]]


def packed(frames, width, height, columns):
    rows=[bytearray(columns*width*4) for _ in range(math.ceil(len(frames)/columns)*height)]
    for index,frame in enumerate(frames):
        if frame is None:
            continue
        x,y=index%columns*width,index//columns*height
        for line,row in enumerate(frame):
            rows[y+line][x*4:(x+width)*4]=row
    return rgba_png(rows)


def mcp_layer(project, animation, frame, layer):
    """Rasterize the package's explicit hand-drawn pixel commands."""
    w,h=project["width"],project["height"]
    pixels=[["."]*w for _ in range(h)]
    clip=project["animations"][animation]
    commands=layer["ops"]+clip.get("layerCels",{}).get(layer["name"],{}).get(str(frame),[])

    def put(x,y,color):
        if 0<=x<w and 0<=y<h:
            pixels[y][x]="." if color=="-" else color

    def line(color, a, b):
        x,y=a
        ex,ey=b
        dx,dy=abs(ex-x),-abs(ey-y)
        sx,sy=1 if x<ex else -1,1 if y<ey else -1
        error=dx+dy
        while True:
            put(x,y,color)
            if (x,y)==(ex,ey):
                break
            e=2*error
            if e>=dy:
                error+=dy
                x+=sx
            if e<=dx:
                error+=dx
                y+=sy

    for command in commands:
        op,*args=command.split()
        if op=="grid":
            x,y=map(int,args[:2])
            for iy,row in enumerate(args[2].split("/")):
                for ix,color in enumerate(row):
                    if color!=".":
                        put(x+ix,y+iy,color)
            continue
        color,*values=args
        nums=list(map(int,values))
        if op in ("box","oval"):
            x,y,width,height=nums
            for iy in range(height):
                for ix in range(width):
                    if op=="box" or ((2*ix+1-width)/width)**2+((2*iy+1-height)/height)**2<=1:
                        put(x+ix,y+iy,color)
        else:
            points=list(zip(nums[::2],nums[1::2]))
            if op=="dot":
                for x,y in points:
                    put(x,y,color)
            elif op=="line":
                for a,b in zip(points,points[1:]):
                    line(color,a,b)
            elif op=="poly":
                edges=list(zip(points,points[1:]+points[:1]))
                for y in range(min(y for x,y in points),max(y for x,y in points)):
                    hits=sorted(x0+(y-y0)*(x1-x0)/(y1-y0) for (x0,y0),(x1,y1) in edges
                                if (y0>y)!=(y1>y))
                    for left,right in zip(hits[::2],hits[1::2]):
                        for x in range(math.ceil(left),math.floor(right)+1):
                            put(x,y,color)
                for a,b in edges:
                    line(color,a,b)
            else:
                raise ValueError(f"Unsupported package drawing operation: {command}")
    colors={k:bytes.fromhex(v.lstrip("#"))+b"\xff" for k,v in project["palette"].items()}
    colors["."]=b"\0"*4
    return [b"".join(colors[c] for c in row) for row in pixels]


def attach_classic_poses():
    """Recover the six provided legacy guard/archer poses as editable grids."""
    source=read_png(ASSETS/"camp_units.png")
    for column,role in ((4,"guard"),(5,"archer")):
        path=PROJECTS/f"classic-{role}.json"
        project=read_json(path)
        reverse={v:k for k,v in project["palette"].items()}
        for i,pose in enumerate(("stride","ready","strike"),1):
            frame=extract(source,column*48,i*48,48,48)
            rows=["".join(reverse[row[x:x+3].hex()] if row[x+3] else "."
                          for x in range(0,len(row),4)) for row in frame]
            project["animations"][pose]={"durations":[180],"tracks":{},"cels":{},
                "layerCels":{"art":{"0":["box - 0 0 48 48","grid 0 0 "+"/".join(rows)]}}}
        path.write_text(json.dumps(project,indent=2)+"\n")


def project_frame(name,clip="view",index=0):
    project=read_json(PROJECTS/(name+".json"))
    return mcp_layer(project,clip,index,project["layers"][0])


def preview_png(data,scale,background=(52,83,52,255)):
    _,_,rows=read_png(data)
    expanded=[]
    for row in rows:
        line=b"".join((row[x:x+4] if row[x+3] else bytes(background))*scale
                      for x in range(0,len(row),4))
        expanded.extend([line]*scale)
    return rgba_png(expanded)


def draft_asset(name):
    if name=="camp_buildings.png":
        return packed([project_frame("camp-buildings",clip,i) for i in range(2)
                       for clip in ("hall","barracks","mine","tower")],64,56,4)
    if name=="camp_units.png":
        frames=[project_frame("classic-"+role) for role in ROLES[1:]]
        for pose in ("stride","ready","strike"):
            frames.extend([None]*4+[project_frame("classic-guard",pose),project_frame("classic-archer",pose),None,None])
        return packed(frames,48,48,8)
    if name=="forest.png":
        return packed([project_frame("forest")],64,64,1)
    if name=="character_animation.png":
        return packed([project_frame("red-scout",f"row_{row}",i) for row in range(11)
                       for i in range(4)],32,32,4)
    if name.startswith("character") and name.endswith("_idle.png"):
        index=int(name[len("character")])
        return packed([project_frame("blossom-idle","view",index)],32,32,1)
    if name=="electric_bee.png":
        project=read_json(PROJECTS/"electric-bee.json")
        frames=[]
        for clip,layer,count in (("wings","wings",4),("arcs","arcs",8),("feet","feet",4)):
            source=next(l for l in project["layers"] if l["name"]==layer)
            frames.extend(mcp_layer(project,clip,i,source) for i in range(count))
            frames.extend([None]*(8-count))
        return packed(frames,56,48,8)
    if name=="marshal_vines.png":
        project=read_json(PROJECTS/"marshal-vines.json")
        return packed([mcp_layer(project,"view",i,project["layers"][0]) for i in range(7)],48,48,7)
    if name=="hero_growth.png":
        frames=[None]*(113*8)
        for profile in ("land","swim"):
            for row in range(6 if profile=="land" else 5):
                name=("hero-growth" if row==0 else f"hero-growth-land-{row}") if profile=="land" else f"hero-growth-swim-{row}"
                project=read_json(PROJECTS/(name+".json"))
                for clip in project["animations"]:
                    if not clip.startswith("growth_"):
                        continue
                    column=int(clip.split("_")[1])
                    slot=row*13+column if profile=="land" else 78+row*7+column
                    for i in range(8):
                        frames[slot*8+i]=mcp_layer(project,clip,i,project["layers"][0])
        return packed(frames,96,88,32)
    raise ValueError(f"Unknown draft atlas {name}")


def sheet_frames(folder):
    metadata=read_json(folder/"sheet.json")
    image=read_png(folder/metadata["sheet"])
    frames=metadata["frames"]
    return [extract(image,f["x"],f["y"],f["w"],f["h"]) for f in frames], [f["ms"] for f in frames]


def build_animations():
    idle_frames, idle_clips, attacks = [], [], []
    special_frames, specials = [], []
    for role in ROLES:
        movement=PACK/"bewegungen"/role
        meta=read_json(movement/"clips.json")
        image=read_png(movement/"atlas.png")
        role_clips=[]
        for direction in DIRECTIONS:
            for gesture in GESTURES:
                clip=meta["directions"][direction][gesture]
                start=len(idle_frames)
                for index in range(clip["start"],clip["start"]+len(clip["durations"])):
                    idle_frames.append(extract(image,index%meta["columns"]*64,index//meta["columns"]*64,64,64))
                role_clips.append((start,clip["durations"]))
        idle_clips.extend(role_clips)
        attack=PACK/"angriffe"/role
        for variant in ("attack","attack2","attack3"):
            image=read_png(attack/f"{variant}-6.png")
            for direction in range(5):
                for frame in range(6):
                    attacks.append(extract(image,frame*64,direction*64,64,64))
    # Keep every special-attack frame and its original timing. Twelve
    # clips share the 160x128 staging grid, with their individual pivots.
    meta=read_json(PACK/"sonderangriffe"/"clips.json")
    for direction in DIRECTIONS:
        for i in (4,5):
            key=f"stage-marshal-{direction.replace('_','-')}/attack{i}"
            clip=meta[key]
            folder=PACK/"sonderangriffe"/clip["folder"]
            frames,times=sheet_frames(folder)
            specials.append((len(special_frames),times,clip["pivot"],clip["keyframe"]))
            special_frames.extend(frames)
    for name in ("dash","hive"):
        clip=meta[f"electric-bee/{name}"]
        frames,times=sheet_frames(PACK/"sonderangriffe"/clip["folder"])
        specials.append((len(special_frames),times,clip["pivot"],clip["keyframe"]))
        special_frames.extend(frames)
    dragonfly=[]
    dragonfly_times=[]
    for name in ("schweben","doppellaser"):
        frames,times=sheet_frames(PACK/"dampflibelle"/"dampflibelle"/name)
        dragonfly_times.append({"name":name,"start":len(dragonfly),"durations":times})
        dragonfly.extend(frames)
    # Large effect clips are split into two sheets, to keep dimensions
    # below the texture limit of common mobile GPUs.
    cut=specials[10][0]
    hero_idle_end=idle_clips[25][0]
    outputs={
        "hero_gestures.png":packed(idle_frames[:hero_idle_end],64,64,32),
        "camp_gestures.png":packed(idle_frames[hero_idle_end:],64,64,64),
        "hero_attacks.png":packed(attacks[:90],64,64,18),
        "camp_attacks.png":packed(attacks[90:],64,64,18),
        "marshal_specials.png":packed(special_frames[:cut],160,128,20),
        "bee_specials.png":packed(special_frames[cut:],160,128,7),
        "dragonfly_sprites.png":packed(dragonfly,64,64,8),
    }
    # The dragonfly is a standalone authored figure, with its independent
    # body and complete laser artwork ready for later gameplay integration.
    laser_frames,laser_times=sheet_frames(PACK/"dampflibelle"/"rubinstrahl"/"doppellaser")
    outputs["dragonfly_laser.png"]=packed(laser_frames,224,112,8)
    laser=read_json(PACK/"dampflibelle"/"clips.json")["rubinstrahl/doppellaser"]
    outputs["dragonfly_clips.json"]=(json.dumps({"level":4,"cell":[64,64],"pivot":[32,32],"columns":8,
                                               "clips":dragonfly_times,
                                               "laser":{"texture":"dragonfly_laser.png","cell":[224,112],
                                                        "columns":8,"durations":laser_times,
                                                        "timeline":laser["timeline"]}},indent=2)+"\n").encode()
    return outputs,idle_clips,specials,cut


def metadata_header(idle_clips,specials,cut):
    maximum=max(len(t) for _,t in idle_clips)
    special_max=max(len(t) for _,t,_,_ in specials)
    lines=["// Generated by tools/export_pack_graphics.py from the supplied clip timings.",
           "#pragma once", "#include <array>","namespace FigureTiming {",
           f"struct IdleClip {{ int start, count, duration; std::array<int,{maximum}> ends; }};",
           f"inline constexpr std::array<IdleClip,{len(idle_clips)}> idle{{{{"]
    def ends(times):
        total=0
        result=[]
        for t in times:
            total+=t
            result.append(total)
        return ",".join(map(str,result))
    for start,times in idle_clips:
        lines.append(f"    {{{start},{len(times)},{sum(times)},{{{ends(times)}}}}},")
    lines+=["}};",f"struct SpecialClip {{ int start, count, duration, pivotX, pivotY, hit; std::array<int,{special_max}> ends; }};",
            f"inline constexpr std::array<SpecialClip,{len(specials)}> special{{{{"]
    for i,(start,times,pivot,hit) in enumerate(specials):
        if i>=10:
            start-=cut
        lines.append(f"    {{{start},{len(times)},{sum(times)},{pivot[0]},{pivot[1]},{sum(times[:hit])},{{{ends(times)}}}}},")
    lines.append("}};")
    bee=read_json(PACK/"sonderangriffe"/"mcp"/"electric-bee.json")
    lines.append("struct BeePose { float x, y, angle; };")
    for clip in ("dash","hive"):
        keys=bee["animations"][clip]["keys"]["bones"]["thorax"]
        lines.append(f"inline constexpr std::array<BeePose,{len(keys)}> bee_{clip}{{{{")
        for frame,x,y,angle in keys:
            lines.append(f"    {{{x},{y},{angle}}},")
        lines.append("}};")
    timeline=read_json(PACK/"dampflibelle"/"clips.json")["rubinstrahl/doppellaser"]["timeline"]
    maximum=[max(math.dist(laser["start"],laser["end"]) for f in timeline for laser in f["lasers"]
                 if laser["eye"]==eye) for eye in range(2)]
    lines.append("struct LaserPose { float x, y, reach; };")
    lines.append(f"inline constexpr std::array<std::array<LaserPose,2>,{len(timeline)}> dragonflyLasers{{{{")
    for frame in timeline:
        entries=[]
        for eye in range(2):
            laser=next((v for v in frame["lasers"] if v["eye"]==eye),None)
            if laser is None:
                entries.append("{0,0,0}")
            else:
                x,y=laser["start"]
                reach=math.dist(laser["start"],laser["end"])/maximum[eye]
                entries.append(f"{{{x-frame['xy'][0]-32},{y-frame['xy'][1]-32},{reach:.6f}f}}")
        lines.append("    {{"+",".join(entries)+"}},")
    lines.append("}};")
    return "\n".join(lines+["} // namespace FigureTiming",""])


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check",action="store_true")
    parser.add_argument("--draft",choices=("hero_growth.png","electric_bee.png","marshal_vines.png",
        "camp_buildings.png","camp_units.png","forest.png","character_animation.png",
        "character0_idle.png","character1_idle.png","character2_idle.png","character3_idle.png"))
    args=parser.parse_args()
    if args.draft:
        outputs={args.draft:draft_asset(args.draft)}
        header=None
    else:
        outputs,idle,specials,cut=build_animations()
        for name in ("camp_buildings.png","camp_units.png","forest.png","character_animation.png",
                     "character0_idle.png","character1_idle.png","character2_idle.png","character3_idle.png"):
            outputs[name]=draft_asset(name)
        header=metadata_header(idle,specials,cut)
    for name,data in outputs.items():
        path=ASSETS/name
        if args.check:
            # Git may check out the dragonfly timeline with CRLF on Windows.
            same=path.read_text(encoding="utf-8")==data.decode("utf-8") if name.endswith(".json") else path.read_bytes()==data
            if name.endswith(".png") and not same:
                same=read_png(path)==read_png(data)
            if not same:
                parser.error(f"{path} differs from the imported drawing sources")
        else:
            path.write_bytes(data)
    if header is not None:
        path=ROOT/"src"/"engine"/"view"/"figure_timing.h"
        if args.check:
            if path.read_text()!=header:
                parser.error("Figure animation timings differ from the source clips")
        else:
            path.write_text(header)


if __name__=="__main__":
    main()
