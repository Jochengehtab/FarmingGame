#!/usr/bin/env python3
"""Hand-drawn travelling merchants, goods and market stalls for the village."""
import argparse
from pathlib import Path

from pixel_png import png_bytes

OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "village_trade.png"
# Each 32px cell has its ground anchor at (16, 30). Columns 0-7 form a
# full stride. Columns 8-9 are resting poses and 10-11 are the market.
INK = {".": (0, 0, 0, 0)}
COLORS = {
    "#": "211b32", "d": "3d2c3c", "b": "6c3e3a", "m": "a35639",
    "o": "cd783f", "t": "ecaa58", "g": "ffd674", "w": "fff1be",
    "u": "f5b475", "n": "ce7754", "h": "8b5140", "y": "de9035",
    "a": "53536a", "l": "a3b4ba", "i": "ecf4dc", "s": "777f92",
    "v": "578548", "p": "a4c558", "r": "ed5343", "f": "ff943c",
}
TONES = (("155259", "168479", "51c4a4"), ("77344a", "c74d4b", "ff9461"),
         ("4b3971", "7861af", "bda1ea"))

HAT = """
.......######
......#Teettt#
.......##EEmm#
......#ggggtto#
.....#gwgtttyyo#
.....#tttyyyoom#
.....#EEEEEeeed#
...##ggggtttttty##
..#tyyyyyyyoooooom#
...##dddbbbbbbbb##
.....#dbbhuuuuuh#
.....#bhnnuu#uu#
.....#dbhnuw#uu#
......#ddhnuuun#
.......#eTTehh#
......#ETTTEEe#
.....#meeEEeed#
"""
COAT = """
...######
..#TTTEEm#
.#TEEEETtg#
.#EeeEEEmo#
.#edeeeEEm#
#eddoooood#
#eEEbbgtmE#
##eeeeebed#
..########
"""
SATCHEL = """
.#######
#mtttgtm#
#tmmmtmo#
#mbbbbbm#
#bmdgtbm#
#bddmbbb#
.#######
"""
CARGO = ("""
...###.
..#lgm##
.#gwtoyb#
#tgombbb#
""", """
...g.wg.
.g.gtg#g
.tywtyty
..tgyyg.
.v.gtt.p
..vpypv.
""", """
..######
.#tmommt#
.#gtbmbb#
#tmm#tmmo#
#gtb#gtmb#
""", """
....###.
..##iil#
.#ilsaa#
.#laom##
..#mtb#
..#tb#.
.#mb#..
""")
STALL = """
.......##################
......#TTTTwwwwTTTTwwwwEE#
.....#TTTTwwwwTTTTwwwwEEEE#
....#TTTTwwwwTTTTwwwwEEEEee#
...#EEEEwtttEEEEwtttEEEEeeee#
..#EEEEttttEEEEttttEEEEeeeeee#
..#eeeeoooeeeeooooeeeeeeeeeee#
..#eee#too#eeE#too#eeE#too#ee#
...###d###d###d###d###d###d##
....#mbdddddddddddddddddmb#
....#mb###############ddmb#
....#mb###############ddmb#
....#mb###############ddmb#
....#mb###############ddmb#
....#tb#################tb#
...#gttttttttttttttttttttto#
...#mmoombmmombmmombmmombbm#
...#bmmmbmmbmbmmbmbmmbmbmbb#
...#bdbbbdbbbdbbbdbbbdbbbbd#
...#mooombmmombmmombmmombbm#
...#bbdbbdbbbdbbbdbbbdbbbbd#
....##.################.##
"""


def atlas():
    image = [["."] * (12 * 32) for _ in range(3 * 32 + 12)]
    for route, shades in enumerate(TONES):
        colors = {**COLORS, **dict(zip("eET", shades))}
        for color in colors.values():
            INK[color] = (*bytes.fromhex(color), 255)

        def put(x, y, grid):
            for dy, row in enumerate(grid.split()):
                for dx, key in enumerate(row):
                    if key != ".":
                        assert 0 <= x + dx < 32 and 0 <= y + dy < 32
                        image[route * 32 + y + dy][cell * 32 + x + dx] = colors[key]

        for cell in range(12):
            if cell >= 10:
                put(0, 7, STALL)
                put(2, 15, CARGO[route + 1])
                put(17, 15, CARGO[route + 1])
                put(10, 11, ".####. #tggtm# #bntun# #bhu#u# .#hhu# #TTeeE# #Eeetg#")
                put(10, 22, "########### #eeeeeeeee# #eEETTTEEe# #eeeeeeeee# ###########")
                put(11, 19, CARGO[route + 1])
                if route == 0:
                    put(12, 1, ".g.tg.g. tg.ggwgt .tygttg. p.tgtg.p .vpytpv. ..#mg#..")
                elif route == 1:
                    put(11, 3, CARGO[2])
                else:
                    put(11, 1, CARGO[3])
                if cell == 11:
                    put(12, 14, "..#..")
                continue
            # One boot stays planted through each half-stride.
            step = ((4, 0), (2, 0), (0, 0), (-2, 0), (-4, 0), (-3, -1), (0, -2), (3, -1))
            still = cell >= 8
            bob = (0, 1, 0, 0, 0, 1, 0, 0, 0, 1)[cell]
            for near in (False, True):
                dx, dy = ((-2 if near else 2), 0) if still else step[(cell + (0 if near else 4)) % 8]
                x = 14 + dx
                put(x, 24 + dy, ".### #adb# #aab# #mmb# " + ("#bmmto#" if near else "#bddbb#") + " ######")
            arm = 0 if still else (-2, -1, 0, 1, 2, 1, 0, -1)[cell]
            put(21 - arm, 16, ".## .#g# .#o# " + ".#m# " * 10 + ".#d#")
            put(18 - arm, 17 + bob, "###. #Ee### #eeutn# .##bh#")
            put(11, 17 + bob, COAT)
            put(4, 13 + bob, SATCHEL)
            put(6, 2 + bob, HAT)
            put(4, 14 + bob, SATCHEL)
            put(11 + arm, 18 + bob, ".###. #TTE# #EEe# #eed# #bmm# #uun# .###")
            put(5, 11 + bob, "####### #ggtto# #mmmbb#")
    for index, goods in enumerate(CARGO):
        for y, row in enumerate(goods.split()):
            for x, key in enumerate(row):
                if key != ".":
                    image[96 + y + 2][index * 12 + x + 1] = COLORS[key]
    return png_bytes(image, palette=INK)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = atlas()
    if args.check:
        from export_pack_graphics import read_png
        if not OUTPUT.exists() or read_png(OUTPUT) != read_png(data):
            parser.error(f"{OUTPUT} differs from the trade sprites")
    else:
        OUTPUT.write_bytes(data)
