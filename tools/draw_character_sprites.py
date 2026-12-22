#!/usr/bin/env python3
"""Draw the farmer on a native 32x32 pixel grid using only the Python standard library.

The script packs the editable pixel grids into PNGs.
Edit character_pose_pixels.json for the artwork and character_pixels.json for its palette.
"""

import argparse
import binascii
import json
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
SIZE = 32
# Explicit editable pixel maps preserve the original silhouettes and color families.
SOURCE = json.loads((Path(__file__).with_name('character_pixels.json')).read_text())
PALETTE = {color: tuple(rgba) for color, rgba in SOURCE['palette'].items()}
POSES_PATH = Path(__file__).with_name('character_pose_pixels.json')


def make_frames():
    """Load the complete on-grid pixel art for every animation pose."""
    return json.loads(POSES_PATH.read_text())


def atlas_for(frames):
    atlas = [['.'] * (4 * SIZE) for _ in range(((len(frames) + 3) // 4) * SIZE)]
    for i, image in enumerate(frames):
        for y, row in enumerate(image):
            for x, color in enumerate(row):
                atlas[(i // 4) * SIZE + y][(i % 4) * SIZE + x] = color
    return atlas


def png_bytes(image, scale=1, background=None, palette=PALETTE):
    def chunk(name, data):
        return struct.pack('>I', len(data)) + name + data + struct.pack('>I', binascii.crc32(name + data) & 0xffffffff)

    rows = bytearray()
    for row in image:
        scanline = bytes(channel for color in row for _ in range(scale)
                         for channel in (background if color == '.' and background else palette[color]))
        for _ in range(scale):
            rows.extend(b'\0' + scanline)
    header = struct.pack('>IIBBBBB', len(image[0]) * scale, len(image) * scale, 8, 6, 0, 0, 0)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) + chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b'')


def validate(frames):
    if len(frames) != 44:
        raise ValueError('Expected 44 poses')
    for index, image in enumerate(frames):
        if len(image) != SIZE or any(len(row) != SIZE for row in image):
            raise ValueError(f'Pose {index} must fit a {SIZE}x{SIZE} cell')
        opaque = {(x, y) for y, row in enumerate(image) for x, color in enumerate(row) if color != '.'}
        # Every pose is one connected figure, including diagonal pixel contacts.
        if not opaque:
            raise ValueError(f'Pose {index} is blank')
        visited, pending = set(), [next(iter(opaque))]
        while pending:
            point = pending.pop()
            if point in visited:
                continue
            visited.add(point)
            x, y = point
            pending.extend((x + dx, y + dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)
                           if (x + dx, y + dy) in opaque and (x + dx, y + dy) not in visited)
        if visited != opaque:
            raise ValueError(f'Detached pixels in pose {index}: {opaque - visited}')
        if any(image[0][x] != '.' or image[-1][x] != '.' for x in range(SIZE)):
            raise ValueError(f'Pose {index} touches a horizontal cell boundary')
        if any(row[0] != '.' or row[-1] != '.' for row in image):
            raise ValueError(f'Pose {index} touches a vertical cell boundary')
        if not all(color in PALETTE for row in image for color in row):
            raise ValueError(f'Unknown palette swatch in pose {index}')
    if len({tuple(frame) for frame in frames[4:12]}) != 8:
        raise ValueError('Every front walking pose must be distinct')
    if len({tuple(frame) for frame in frames[36:44]}) != 8:
        raise ValueError('Every rear walking pose must be distinct')

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'assets/character_animation.png')
    parser.add_argument('--preview', type=Path, help='Optional 6x, nearest-neighbor atlas preview')
    parser.add_argument('--frames-dir', type=Path, help='Write every pose separately at native and 8x preview size')
    parser.add_argument('--check', action='store_true', help='Validate that the checked-in PNG matches the pixel source')
    args = parser.parse_args()
    frames = make_frames()
    validate(frames)
    atlas = atlas_for(frames)
    data = png_bytes(atlas)
    if args.check:
        from export_pack_graphics import read_png
        if not args.output.exists() or read_png(args.output) != read_png(data):
            parser.error(f'{args.output} does not match the pixel source; regenerate it')
        print('Pixel atlas is reproducible; all 44 poses are connected and within their cells.')
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(data)
        print(f'Wrote {args.output}: {len(atlas[0])}x{len(atlas)} RGBA, {len(frames)} native 32x32 frames, {len(PALETTE) - 1} opaque colors.')
    if args.frames_dir:
        args.frames_dir.mkdir(parents=True, exist_ok=True)
        for index, image in enumerate(frames):
            (args.frames_dir / f'frame-{index:02}.png').write_bytes(png_bytes(image))
            (args.frames_dir / f'frame-{index:02}-8x.png').write_bytes(png_bytes(image, scale=8, background=(238, 240, 237, 255)))
        print(f'Wrote {len(frames)} individual native frames and previews to {args.frames_dir}')
    if args.preview:
        args.preview.parent.mkdir(parents=True, exist_ok=True)
        args.preview.write_bytes(png_bytes(atlas, scale=6, background=(238, 240, 237, 255)))
        print(f'Wrote pixel preview: {args.preview}')


if __name__ == '__main__':
    main()
