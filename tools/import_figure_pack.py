#!/usr/bin/env python3
"""Import the supplied FarmingGame figure pack and its editable drawing sources."""
import argparse
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
ROLES = ("hero", "worker", "blade", "shield", "spark", "guard", "archer", "enemy_worker", "marshal")


def copy_file(source, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    if source.suffix in (".json",".txt"):
        data=source.read_bytes().replace(b"\r\n",b"\n")
        if destination.exists() and b"\r\n" in destination.read_bytes():
            data=data.replace(b"\n",b"\r\n")
        destination.write_bytes(data)
    else:
        shutil.copyfile(source, destination)


def import_pack(source):
    draft = source / "entwurf"
    # Preserve the package's original PNGs, character archives and drawing projects.
    for folder in ("assets", "art/characters", "art/pixelart", "tools/sprite_sheets"):
        for path in (draft / folder).iterdir():
            if path.is_file():
                copy_file(path, ROOT / folder / path.name)
    for name in ("character_pixels.json", "character_pose_pixels.json"):
        copy_file(draft / "tools" / name, ROOT / "tools" / name)
    for path in (draft / "android").rglob("*.png"):
        copy_file(path, ROOT / path.relative_to(draft))

    # These seven files contain the hand-drawn embedded rasters. Preserve the
    # project's existing line endings and file modes when copying the art.
    for path in (draft / "src").rglob("*"):
        if not path.is_file():
            continue
        target = ROOT / path.relative_to(draft)
        old = target.read_bytes()
        new = path.read_bytes().replace(b"\r\n", b"\n")
        target.write_bytes(new.replace(b"\n", b"\r\n") if b"\r\n" in old else new)

    # Keep the independent sets in their own directories: many MCP IDs recur.
    # Sheet PNGs contain every lossless frame, so the duplicate preview GIFs,
    # HTML pages and individual frame PNGs are not needed to rebuild game art.
    archive = ROOT / "art" / "figure_pack"
    for folder in ("bewegungen", "angriffe"):
        for role in ROLES:
            directory = source / folder / role
            for path in directory.glob("*.png"):
                copy_file(path, archive / path.relative_to(source))
            copy_file(directory / "clips.json", archive / folder / role / "clips.json")
            for path in (directory / "mcp").glob("*.json"):
                copy_file(path, archive / path.relative_to(source))
    for folder in ("sonderangriffe", "dampflibelle"):
        for path in (source / folder).rglob("*"):
            if not path.is_file():
                continue
            if (path.name in {"sheet.png", "sheet.json", "sechs.png", "clips.json"}
                    or "mcp" in path.relative_to(source / folder).parts
                    or "sfx" in path.relative_to(source / folder).parts):
                copy_file(path, archive / path.relative_to(source))
    for path in (source / "raster").iterdir():
        if path.is_file():
            copy_file(path, archive / "raster" / path.name)
    for folder in ("sonderangriffe", "dampflibelle"):
        for path in (source / folder).glob("*.png"):
            copy_file(path, archive / path.relative_to(source))
    for path in (source / "LIESMICH.txt", source / "Dampflibelle.png"):
        copy_file(path, archive / path.name)
    for folder in ("entwurf", "bewegungen", "angriffe", "sonderangriffe", "dampflibelle"):
        copy_file(source / folder / "Hinweise.txt", archive / folder / "Hinweise.txt")
    from export_pack_graphics import attach_classic_poses
    attach_classic_poses()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    import_pack(parser.parse_args().source)
