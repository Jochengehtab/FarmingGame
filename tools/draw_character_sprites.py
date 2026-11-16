#!/usr/bin/env python3
"""Draw the farmer on a native 32x32 pixel grid using only the Python standard library.

The original character is recorded in editable pixel maps beside this script.
No image-model calls, resampling, gradients or antialiasing are used.
Edit character_pixels.json and the integer pose coordinates below to change the art.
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
PALETTE.update({'u': (28, 105, 151, 255), 'v': (104, 195, 219, 255), 'f': (216, 239, 235, 255)})
ORIGINAL_IDLE = [[list(row) for row in frame] for frame in SOURCE['idle']]

# (ankle x, ankle y, knee x, knee y), eight deliberately drawn walking poses.
# Frames 0..4 plant this foot and move it back three pixels per frame.
# Rendered at 2x, that cancels the player's six world units of travel per frame.
# Frames 5..7 lift the foot, bend the knee and swing forward for the next contact.
LEG_POSES = (
    (22, 28, 20, 25),
    (19, 28, 18, 25),
    (16, 28, 16, 25),
    (13, 28, 14, 25),
    (10, 28, 12, 25),
    (13, 26, 11, 24),
    (16, 25, 14, 23),
    (19, 27, 18, 24),
)
# Foreground elbow and wrist; this arm swings opposite the foreground leg.
ARMS = (
    ((21, 18), (20, 19)),  # left contact: near hand swings back, away from the knee
    ((22, 19), (21, 21)),  # down
    ((23, 20), (23, 21)),  # passing
    ((24, 19), (24, 20)),  # up
    ((24, 18), (25, 19)),  # right contact: near hand forward
    ((23, 19), (24, 20)),  # down
    ((22, 20), (22, 21)),  # passing
    ((21, 19), (21, 20)),  # up
)
# Always draw the second arm on the same side of the coat, with the same material.
FAR_ARMS = (
    ((9, 19), (10, 20)),
    ((8, 20), (9, 21)),
    ((7, 20), (7, 22)),
    ((7, 19), (6, 21)),
    ((8, 18), (6, 20)),
    ((7, 19), (6, 21)),
    ((8, 20), (7, 22)),
    ((9, 20), (9, 21)),
)

BOB = (0, 1, 0, -1, 0, 1, 0, -1)

# All clips use exactly the same dark material, including the idle arms.
ARM_OUTLINE = 'O'
ARM_FILL = 'd'
ARM_GLOVE = 't'
IDLE_ARMS = (
    ((23, 18), (24, 20)),
    ((22, 19), (24, 21)),
    ((22, 19), (23, 21)),
    ((22, 19), (24, 21)),
)
IDLE_FAR_ARMS = (
    ((7, 19), (8, 21)),
    ((7, 20), (8, 22)),
    ((8, 20), (9, 21)),
    ((7, 20), (8, 22)),
)


def canvas(width=SIZE, height=SIZE, color='.'):
    return [[color for _ in range(width)] for _ in range(height)]


def pixel(image, x, y, color):
    if not (0 <= y < len(image) and 0 <= x < len(image[0])):
        raise ValueError(f'Pixel outside canvas: {(x, y)}')
    image[y][x] = color


def rect(image, x0, y0, x1, y1, color):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            pixel(image, x, y, color)


def line(image, start, end, color, radius=0):
    """Integer Bresenham stroke, with square pixel brushes and no antialiasing."""
    x, y = start
    x1, y1 = end
    dx, dy = abs(x1 - x), -abs(y1 - y)
    sx, sy = (1 if x < x1 else -1), (1 if y < y1 else -1)
    error = dx + dy
    while True:
        rect(image, x - radius, y - radius, x + radius, y + radius, color)
        if (x, y) == (x1, y1):
            return
        twice = 2 * error
        if twice >= dy:
            error += dy
            x += sx
        if twice <= dx:
            error += dx
            y += sy


def stamp(image, x, y, rows):
    for row_y, row in enumerate(rows):
        for row_x, color in enumerate(row):
            if color != '.':
                pixel(image, x + row_x, y + row_y, color)


def leg(image, hip, pose, far=False):
    ankle_x, ankle_y, knee_x, knee_y = pose
    knee, ankle = (knee_x, knee_y), (ankle_x, ankle_y)
    line(image, hip, knee, 'O', 1)
    line(image, knee, ankle, 'O', 1)
    line(image, hip, knee, 'd' if far else 'T')
    line(image, knee, ankle, 't')
    # The dark boots have the same three gray swatches as the original character.
    rect(image, ankle_x - 1, ankle_y - 1, ankle_x + 2, ankle_y, 'd')
    rect(image, ankle_x - 1, ankle_y + 1, ankle_x + 3, ankle_y + 1, 'O')
    pixel(image, ankle_x, ankle_y - 1, 't' if far else 'T')
    pixel(image, ankle_x + 2, ankle_y, 'd' if far else 't')


def arm(image, shoulder, elbow, wrist):
    line(image, shoulder, elbow, ARM_OUTLINE, 1)
    line(image, elbow, wrist, ARM_OUTLINE, 1)
    line(image, shoulder, elbow, ARM_FILL)
    line(image, elbow, wrist, ARM_FILL)
    x, y = wrist
    rect(image, x - 1, y - 1, x + 1, y + 1, ARM_OUTLINE)
    rect(image, x - 1, y - 1, x, y, ARM_GLOVE)


def without_original_arm(original):
    # Remove the old differently shaded right arm before drawing either clip.
    image = [row[:] for row in original]
    # Raised shoulders in the old idle poses reach into the head's rows.
    # Keep visor/hat colors there, but remove old gray arm fragments as well.
    for y in range(14, min(17, len(image))):
        for x in range(21, SIZE):
            if image[y][x] in {'O', 'd', 't', 'T'}:
                image[y][x] = '.'
    for y in range(17, min(23, len(image))):
        for x in range(21, SIZE):
            image[y][x] = '.'
    return image


def frame(bob, near_leg, far_leg, near_arm, far_arm):
    image = canvas()
    leg(image, (11, 22 + bob), far_leg, far=True)
    leg(image, (18, 22 + bob), near_leg)
    # Preserve the original hat, white visor, coat and backpack pixel-for-pixel.
    # Only the foreground arm is replaced by its explicitly drawn pose.
    body = without_original_arm(ORIGINAL_IDLE[0][:23])
    stamp(image, 0, bob, body)
    arm(image, (9, 17 + bob), *far_arm)
    arm(image, (21, 17 + bob), *near_arm)
    # Original face and brim stay in front of the shoulder, unchanged.
    stamp(image, 0, bob, without_original_arm(ORIGINAL_IDLE[0][:17]))
    return image


# One complete paddle stroke, authored frame by frame in the same pixel material.
SWIM_ARMS = (
    ((24, 24), (27, 25)),  # extended glide, hands touching the surface
    ((25, 25), (27, 26)),  # catch
    ((24, 26), (26, 26)),  # outward sweep
    ((22, 26), (23, 26)),  # pull
    ((21, 25), (21, 27)),  # hands under chest
    ((22, 24), (23, 26)),  # recover
    ((24, 24), (25, 25)),  # reach
    ((24, 24), (27, 25)),  # settle into glide
)
SWIM_FAR_ARMS = (
    ((16, 24), (20, 25)),
    ((15, 25), (18, 27)),
    ((11, 26), (9, 27)),
    ((10, 25), (8, 26)),
    ((11, 24), (11, 26)),
    ((13, 24), (14, 25)),
    ((15, 24), (17, 25)),
    ((16, 24), (20, 25)),
)
SWIM_BOB = (0, 0, 1, 1, 0, 0, -1, -1)


def swim_frame(index):
    image = canvas()
    bob = SWIM_BOB[index]
    # Draw the coat behind the head: this forward-leaning silhouette reads as
    # swimming rather than an upright walk with the legs cut off.
    original = without_original_arm(ORIGINAL_IDLE[0])
    for y in range(15, 23):
        for x, color in enumerate(original[y]):
            if color == '.' or (y < 17 and color not in {'b', 'B', 'C', 's', 'c'}):
                continue
            target_y = y + 4 + bob
            if target_y <= 26:
                pixel(image, x - 1, target_y, color)
    near = tuple((x, y + bob) for x, y in SWIM_ARMS[index])
    far = tuple((x, y + bob) for x, y in SWIM_FAR_ARMS[index])
    arm(image, (13, 23 + bob), *far)
    arm(image, (21, 22 + bob), *near)
    # Reflected water light catches the submerged lower edge of each glove.
    for _, (wrist_x, wrist_y) in (near, far):
        pixel(image, wrist_x - 1, wrist_y + 1, 'u')
        pixel(image, wrist_x, wrist_y + 1, 'v')
    # Shift the intact original head forward, with one-pixel breathing motion.
    stamp(image, 2, 3 + bob, without_original_arm(ORIGINAL_IDLE[0][:17]))
    # Small broken surface highlights replace the rigid blue bar under the sprite.
    line(image, (8, 26), (11, 26), 'u')
    line(image, (9, 27), (12, 27), 'v')
    pixel(image, 10, 27, 'f')
    line(image, (19, 26), (24, 26), 'u')
    line(image, (20, 27), (23, 27), 'v')
    pixel(image, 22, 27, 'f')
    return image


def water_entry_frame(stage):
    if stage == 3:
        return swim_frame(0)
    # Three complete stepping poses sink into the surface without stretching.
    pose = frame(0, LEG_POSES[stage], LEG_POSES[(stage + 4) % 8],
                 ARMS[stage], FAR_ARMS[stage])
    image = canvas()
    for y, row in enumerate(pose):
        for x, color in enumerate(row):
            if color != '.' and y + stage <= 28:
                pixel(image, x, y + stage, color)
    if stage:
        line(image, (11, 28), (22, 28), 'u')
        line(image, (12, 28), (14, 28), 'v')
        line(image, (19, 28), (21, 28), 'f')
    return image


def make_frames():
    frames = []
    for index, original in enumerate(ORIGINAL_IDLE):
        idle = without_original_arm(original)
        arm(idle, (9, 17), *IDLE_FAR_ARMS[index])
        arm(idle, (21, 17), *IDLE_ARMS[index])
        stamp(idle, 0, 0, without_original_arm(original[:17]))
        frames.append(idle)
    for i in range(8):
        bob = BOB[i]
        elbow, wrist = ARMS[i]
        near_arm = ((elbow[0], elbow[1] + bob), (wrist[0], wrist[1] + bob))
        far_elbow, far_wrist = FAR_ARMS[i]
        far_arm = ((far_elbow[0], far_elbow[1] + bob), (far_wrist[0], far_wrist[1] + bob))
        frames.append(frame(bob, LEG_POSES[i], LEG_POSES[(i + 4) % 8], near_arm, far_arm))
    frames.extend([
        frame(2, (22, 28, 23, 26), (12, 28, 11, 26), ((24, 22), (23, 24)), ((10, 22), (10, 24))),
        frame(-1, (21, 25, 23, 24), (14, 25, 12, 24), ((25, 17), (27, 15)), ((8, 17), (6, 15))),
        frame(0, (22, 27, 21, 25), (13, 27, 14, 25), ((24, 19), (26, 20)), ((8, 19), (6, 20))),
        frame(2, (23, 28, 24, 26), (12, 28, 11, 26), ((24, 21), (25, 23)), ((11, 21), (10, 23))),
    ])
    frames.extend(swim_frame(index) for index in range(8))
    entry = [water_entry_frame(stage) for stage in range(4)]
    frames.extend(entry)
    frames.extend([row[:] for row in image] for image in reversed(entry))
    return frames


def atlas_for(frames):
    atlas = canvas(128, 256)
    for i, image in enumerate(frames):
        for y, row in enumerate(image):
            for x, color in enumerate(row):
                atlas[(i // 4) * SIZE + y][(i % 4) * SIZE + x] = color
    return atlas


def png_bytes(image, scale=1, background=None):
    def chunk(name, data):
        return struct.pack('>I', len(data)) + name + data + struct.pack('>I', binascii.crc32(name + data) & 0xffffffff)

    rows = bytearray()
    for row in image:
        scanline = bytes(channel for color in row for _ in range(scale)
                         for channel in (background if color == '.' and background else PALETTE[color]))
        for _ in range(scale):
            rows.extend(b'\0' + scanline)
    header = struct.pack('>IIBBBBB', len(image[0]) * scale, len(image) * scale, 8, 6, 0, 0, 0)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', header) + chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b'')


def validate(frames):
    if len(frames) != 32:
        raise ValueError('Expected 32 poses')
    for index, image in enumerate(frames):
        opaque = {(x, y) for y, row in enumerate(image) for x, color in enumerate(row) if color != '.'}
        # Every pose is one connected figure, including diagonal pixel contacts.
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
    # Preserve the complete original hat, visor and upper coat in every walk pose.
    for index, bob in enumerate(BOB):
        for y, row in enumerate(without_original_arm(ORIGINAL_IDLE[0][:17])):
            for x, color in enumerate(row):
                if color != '.' and frames[4 + index][y + bob][x] != color:
                    raise ValueError(f'Original character design changed in walk pose {index}')
    # Both idle and walking hands must use the same shade, without occlusion.
    clips = [(index, 0, IDLE_ARMS[index], IDLE_FAR_ARMS[index]) for index in range(4)]
    clips += [(4 + index, bob, ARMS[index], FAR_ARMS[index]) for index, bob in enumerate(BOB)]
    for index, bob, near, far in clips:
        for _, wrist in (near, far):
            if frames[index][wrist[1] + bob - 1][wrist[0] - 1] != ARM_GLOVE:
                raise ValueError(f'Glove changes color or is hidden in pose {index}')
    for index in range(4):
        for y, row in enumerate(without_original_arm(ORIGINAL_IDLE[index][:17])):
            for x, color in enumerate(row):
                if color != '.' and frames[index][y][x] != color:
                    raise ValueError(f'Original head changed in idle pose {index}')
    for index in range(16, 24):
        for y, row in enumerate(without_original_arm(ORIGINAL_IDLE[0][:17])):
            for x, color in enumerate(row):
                if color != '.' and frames[index][y + 3 + SWIM_BOB[index - 16]][x + 2] != color:
                    raise ValueError(f'Original head changed in swim pose {index}')
    if len(set(IDLE_FAR_ARMS)) < 3:
        raise ValueError('Idle arm must have distinct relaxed poses')
    if len({tuple(tuple(row) for row in f) for f in frames[4:12]}) != 8:
        raise ValueError('Every walking pose must be distinct')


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
        if not args.output.exists() or args.output.read_bytes() != data:
            parser.error(f'{args.output} does not match the pixel source; regenerate it')
        print('Pixel atlas is reproducible; all 32 poses are connected and within their cells.')
    else:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(data)
        print(f'Wrote {args.output}: 128x256 RGBA, 32 native 32x32 frames, {len(PALETTE) - 1} opaque colors.')
    if args.frames_dir:
        args.frames_dir.mkdir(parents=True, exist_ok=True)
        for index, image in enumerate(frames):
            (args.frames_dir / f'frame-{index:02}.png').write_bytes(png_bytes(image))
            (args.frames_dir / f'frame-{index:02}-8x.png').write_bytes(png_bytes(image, scale=8, background=(238, 240, 237, 255)))
        print(f'Wrote 32 individual native frames and previews to {args.frames_dir}')
    if args.preview:
        args.preview.parent.mkdir(parents=True, exist_ok=True)
        args.preview.write_bytes(png_bytes(atlas, scale=6, background=(238, 240, 237, 255)))
        print(f'Wrote pixel preview: {args.preview}')


if __name__ == '__main__':
    main()
