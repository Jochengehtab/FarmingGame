#!/usr/bin/env python3
"""Rebuild the three runtime atlases from archived, editable MCP projects.

Only Python's standard library is needed for the game build and --check.
The archived SQLite files retain the original artwork, complete recording,
animation timelines, palette and per-frame layer data.
"""
import argparse
from contextlib import closing
import gzip
import json
from pathlib import Path
import shutil
import sqlite3
import struct
import tempfile
import zlib

from pixel_png import png_bytes

ROOT=Path(__file__).resolve().parents[1]
ROLES=("hero","worker","blade","shield","spark","guard","archer","enemy_worker","marshal")
SPIN={"hero","blade","shield","spark"}
DIRECTIONS=("front","front_left","left","back_left","back")


def load_project(path):
    with tempfile.TemporaryDirectory() as temp_dir:
        database=Path(temp_dir)/"art.sqlite3"
        with gzip.open(path,"rb") as source, database.open("wb") as target:
            shutil.copyfileobj(source,target)
        with closing(sqlite3.connect(database)) as connection:
            row=connection.execute("SELECT state FROM events ORDER BY revision DESC LIMIT 1").fetchone()
            if row is None:
                raise ValueError(f"Empty MCP project {path}")
            return json.loads(row[0])


def palette_for(state):
    palette={key: tuple(bytes.fromhex(value[1:]+("ff" if len(value)==7 else ""))) for key,value in state["palette"].items()}
    if palette.get("_") != (0,0,0,0) or any(len(value)!=4 or value[3]!=255 for key,value in palette.items() if key!="_"):
        raise ValueError("Character palette must use opaque colors and one transparent key")
    return palette


def poses_for(state,role,profile):
    width=64 if profile=="land" else 32
    anchor=[32,56] if profile=="land" else [16,28]
    columns=13 if profile=="land" else 7
    expected={(row,col) for row in range(5) for col in range(columns)}
    if profile=="land" and role in SPIN:
        expected.update((5,col) for col in range(7,13))
    if (state["width"],state["height"],state["profile"])!=(width,width,profile):
        raise ValueError(f"{role}/{profile}: wrong project profile or cell size")
    palette=palette_for(state)
    frames={}
    overlays={}
    for name,item in state["frames"].items():
        slot=item["row"],item["column"]
        if slot in frames or item["anchor"]!=anchor:
            raise ValueError(f"{role}/{profile}/{name}: duplicate slot or incorrect anchor")
        pixels=["_"]*(width*width)
        for layer in state["layers"]:
            values=item["pixels"][layer]
            if len(values)!=len(pixels) or any(key not in palette for key in values):
                raise ValueError(f"{role}/{profile}/{name}: invalid layer")
            if layer=="cracks":
                if role!="marshal":
                    raise ValueError(f"{role}/{profile}: unexpected corruption layer")
                overlays[slot]=values
                continue
            for i,key in enumerate(values):
                if key!="_":
                    pixels[i]=key
        if sum(key!="_" for key in pixels)<100:
            raise ValueError(f"{role}/{profile}/{name}: blank or incomplete pose")
        if profile=="land" and any(key!="_" for key in pixels[56*width:]):
            raise ValueError(f"{role}/{name}: pixels below foot anchor")
        if role=="hero" and profile=="land" and slot[0]<5 and 1<=slot[1]<=6:
            if not any(key!="_" for key in pixels[55*width:56*width]):
                raise ValueError(f"{name}: no planted foot on the ground line")
            opaque={(i%width,i//width) for i,key in enumerate(pixels) if key!="_"}
            visited=set()
            pending=[next(iter(opaque))]
            while pending:
                point=pending.pop()
                if point in visited:
                    continue
                visited.add(point)
                x,y=point
                pending.extend((x+dx,y+dy) for dx in (-1,0,1) for dy in (-1,0,1)
                               if (x+dx,y+dy) in opaque and (x+dx,y+dy) not in visited)
            if visited!=opaque:
                raise ValueError(f"{name}: detached pixels in the walking figure")
        frames[slot]=pixels
    if set(frames)!=expected:
        raise ValueError(f"{role}/{profile}: missing {expected-set(frames)} or extra {set(frames)-expected} slots")
    if role=="marshal":
        if set(overlays)!=expected:
            raise ValueError(f"{role}/{profile}: missing corruption overlays")
        for slot,overlay in overlays.items():
            if not any(key!="_" for key in overlay) or any(
                    key!="_" and frames[slot][i]=="_" for i,key in enumerate(overlay)):
                raise ValueError(f"{role}/{profile}: empty or detached cracks in slot {slot}")
    for row in range(5):
        groups=(range(1,7),range(7,13)) if profile=="land" else (range(1,7),)
        for columns in groups:
            if len({tuple(frames[row,col]) for col in columns})!=6:
                raise ValueError(f"{role}/{profile}: duplicate motion frames in row {row}")
    if profile=="land" and role in SPIN and len({tuple(frames[5,col]) for col in range(7,13)})!=6:
        raise ValueError(f"{role}: duplicate spin poses")
    clips=state.get("animations",{})
    for direction in DIRECTIONS:
        for action,count in (("idle",1),("walk",6),("attack",6)) if profile=="land" else (("idle",1),("swim",6)):
            name=f"{action}_{direction}"
            if name not in clips or len(clips[name]["steps"])!=count:
                raise ValueError(f"{role}/{profile}: missing or incomplete animation {name}")
    if profile=="land" and role in SPIN and len(clips.get("spin",{}).get("steps",[]))!=6:
        raise ValueError(f"{role}: missing spin animation")
    return frames,palette,overlays


def place(atlas,frames,cell,column_offset,row_offset):
    for (row,col),pixels in frames.items():
        x,y=(column_offset+col)*cell,(row_offset+row)*cell
        for i in range(cell):
            atlas[y+i][x:x+cell]=pixels[i*cell:(i+1)*cell]


def build(sources):
    hero=[["_"]*(13*64) for _ in range(6*64)]
    camp=[["_"]*(26*64) for _ in range(24*64)]
    swim=[["_"]*(7*32) for _ in range(45*32)]
    marshal_land=[["_"]*(13*64) for _ in range(6*64)]
    marshal_swim=[["_"]*(7*32) for _ in range(5*32)]
    palette={}
    count=0
    for i,role in enumerate(ROLES):
        for profile in ("land","swim"):
            frames,current_palette,overlays=poses_for(load_project(sources/f"{role}-{profile}.sqlite3.gz"),role,profile)
            for key, color in current_palette.items():
                if key in palette and palette[key] != color:
                    raise ValueError(f"{role}/{profile}: shared color {key} differs")
                palette[key] = color
            count+=len(frames)
            if profile=="swim":
                place(swim,frames,32,0,i*5)
                if role=="marshal":
                    place(marshal_swim,overlays,32,0,0)
            elif i==0:
                place(hero,frames,64,0,0)
            else:
                unit=i-1
                place(camp,frames,64,unit//4*13,unit%4*6)
                if role=="marshal":
                    place(marshal_land,overlays,64,0,0)
    if count!=924:
        raise ValueError(f"Expected 924 authored frames, got {count}")
    return {name:png_bytes(atlas,palette=palette) for name,atlas in (
        ("hero_sprites.png",hero),("camp_unit_sprites.png",camp),("swim_sprites.png",swim),
        ("marshal_cracks.png",marshal_land),("marshal_swim_cracks.png",marshal_swim))}


def png_content(data):
    """Compare lossless pixel streams across different zlib versions."""
    if data[:8]!=b"\x89PNG\r\n\x1a\n":
        raise ValueError("Invalid PNG signature")
    header=None
    chunks=[]
    position=8
    while position<len(data):
        size=struct.unpack_from(">I",data,position)[0]
        name=data[position+4:position+8]
        contents=data[position+8:position+8+size]
        if name==b"IHDR":
            header=contents
        elif name==b"IDAT":
            chunks.append(contents)
        position+=size+12
    return header,zlib.decompress(b"".join(chunks))


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sources",type=Path,default=ROOT/"art"/"characters")
    parser.add_argument("--output",type=Path,default=ROOT/"assets")
    parser.add_argument("--check",action="store_true",help="Verify all original poses and installed atlas pixels")
    args=parser.parse_args()
    generated=build(args.sources)
    for name,data in generated.items():
        path=args.output/name
        if args.check:
            if not path.is_file() or png_content(path.read_bytes())!=png_content(data):
                parser.error(f"{path} differs from the original MCP project source")
        else:
            args.output.mkdir(parents=True,exist_ok=True)
            path.write_bytes(data)
    print("924 original frames validated across the hero, camp and swimming atlases.")


if __name__=="__main__":
    main()
