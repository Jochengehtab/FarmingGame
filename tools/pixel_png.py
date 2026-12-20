"""Encode explicit palette-indexed pixel grids as lossless RGBA PNGs."""

import binascii
import struct
import zlib


def png_bytes(image, scale=1, background=None, *, palette):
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
