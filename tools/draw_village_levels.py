#!/usr/bin/env python3
"""Hand-drawn silver and gold additions for the village and its ranks."""
import argparse
from pathlib import Path

from draw_village_trade import TONES
from pixel_png import png_bytes

OUTPUT = Path(__file__).resolve().parents[1] / "assets" / "village_levels.png"

# Same light, stone, wood and faction colours as camp_buildings.png.
BASE = {"#": "211b36", "d": "39344f", "s": "575373", "b": "50283b", "m": "884138",
        "o": "f28a3c", "g": "ffc552", "w": "ffebaf", "p": "f2bf82", "i": "fffff1",
        "u": "88a0b7", "v": "bbdeda"}
SIDES = (("14344e", "126174", "15a498", "63e1b4"), ("501937", "8e193f", "d93646", "ff7851"))
METALS = (("39344f", "575373", "88a0b7", "bbdeda", "eafff6"),
          ("50283b", "884138", "dc6d32", "ffc552", "ffebaf"))
SIZES = ((58, 52), (46, 38), (46, 36), (36, 46))

# Rows are separated by whitespace. A dot leaves the underlying sprite visible.
CUPOLA = """
......###......
.....#HAa#.....
......#a#......
.....#AAa#.....
....#TTFEe#....
...#TFFEFee#...
..#TFEFFEEEE#..
.#AAhaaaahhae#.
#HHAAAaaahhaaL#
.##pbbmwmbbL##.
..#wg#wwg#ms#..
..#pg#ggo#md#..
..#pg#ogg#ms#..
..#ohdddddmb#..
.#HHAAAaahhaL#.
.#LhhhhhLLLLL#.
..###########..
"""
SPIRE = """
....###....
....#H#....
...#AaL#...
...#TTF#...
..#TFFEE#..
..#TFEEE#..
.#TFFEEEe#.
#HAAAahhaL#
#ahhhhLLLh#
.#phbbhsd#.
.#pg#ghsd#.
.#pg#ghsd#.
.#pg#ghsd#.
.#wphohsd#.
#HAAAaahhL#
#LhhhLLLLL#
.#########.
"""
PENNANT = """
#HAAAhha#
#ahhhhaL#
#TFFFEee#
#TFAAFeL#
#TFHAFeL#
#TFAAFeL#
#TFFFeLL#
#TEFeeL##
.#TFeeL#.
..#AaL#..
...#L#...
"""
BLADES = """
###.........###
#HH#.......#AH#
#AHH#.....#AHa#
.#AHH#...#AHh#.
..#AHH#.#AHh#..
...#AHH#AHh#...
....#AHHHh#....
...g.#AHh#.g...
...#g#AAa#g#...
....#o#mmo#....
...#og#.#mg#...
..#gm#g.g#mo#..
..###.....###..
"""
FLUE = """
.#########
#HAAAAahaL#
#ahhhaLhhL#
.#wmombbd#.
.#ogommbb#.
.#LLLhLLd#.
.#ppgombb#.
.#moobmbd#.
.#gommbbd#.
.#haahhLL#.
..#######..
"""
BOILER = """
.....####...
....#HAah#..
...#HALLaL#.
..#HALggLh#.
.#HALgwggLh#
.#HhLoogoLh#
.#AaLmmmmLh#
#HHAAAaahha#
#Lbbmmmmbbd#
#A#o#ww#g#L#
#h#g#ww#o#d#
#h#o#go#m#d#
#L#mbobmb#d#
#AAAaahhhLL#
#hhhLLLddLL#
.#########..
"""
VEIN = """
......##......
.....#iT#.....
.....#iTF#....
.##.#TTTF#.##.
#iT##TTFF##iT#
#TTF#TFFEE#TF#
.#TF#TFFEE#FE#
.#TFFTFEEEFE#.
..#FFEFEEeEe#.
..#hEEeEeed#..
.#asdddsdse#..
#hsddssddd#...
.#########....
"""
LANTERN = """
.#####
#HAaah#
#hLLhL#
#aowgh#
#Hwigh#
#Awgoh#
#Loomb#
#AAahh#
.#####
"""
RAMPART = """
...####.....
..#HAah#....
..#ALLh#....
..#wpdL#....
..#ppsh###..
..#sds#HAa#.
.#HAaahhLLL#
.#LhLLhsddL#
..#wpbmsdL#.
..#wp#msdL#.
..#wp#msdL#.
..#ppbmsdL#.
..#HAaaahL#.
..#LhhhLLL#.
...#psddL#..
...#dsLL#...
....####....
"""


def hall(put, gold):
    put(22, 10, CUPOLA)
    put(16, 29, PENNANT)
    put(36, 29, PENNANT)
    if gold:
        put(4, 9, SPIRE)
        put(44, 9, SPIRE)
        put(23, 34, "...###..###... ..#HAAaaahh#.. .#AhLLLhLLaL#. #Aa########aL# #h#........#L#")


def barracks(put, gold):
    put(23, 0, FLUE)
    put(11, 6, BLADES)
    put(6, 18, PENNANT)
    if gold:
        put(30, 17, BOILER)
        put(4, 0, """
###.######
#A##TTTTFE#
#a#TFggFEE##
#h#TTgFEEe#
#a#FFEEee#
#h#######
#a# #L# #a# #L# #a# #L# #a# #L# #a#
""")


def mine(put, gold):
    put(3, 10, VEIN)
    put(8, 20, LANTERN)
    put(29, 19, LANTERN)
    if gold:
        put(29, 2, VEIN)
        put(13, 8, """
........#####........
....####HHAAa####....
..##HHAAHHAAaaahh##..
.#HAahhhALLLahhhaah#.
#AaLLbmb#TTF#bbbLhaL#
#ha#....#TFE#....#Lh#
#a#......#Fe#.....#h#
#L#.......##......#L#
""")
        put(7, 28, "#HAAAahh# #hhLLhLL#")
        put(29, 27, "#HAAAahh# #hhLLhLL#")


def tower(put, gold):
    put(0, 7, RAMPART)
    put(24, 7, RAMPART, flip=True)
    put(10, 19, PENNANT)
    if gold:
        put(10, 4, CUPOLA)
        for x in (5, 27):
            put(x, 23, "### #A# #h# #a# #h# #a# #h# #a# #h# #a# #h# #a# #h# #a# #h#")
        put(4, 37, "####### #HAAahh# #ahhLLL#")
        put(22, 37, "####### #HAAahh# #ahhLLL#")

# Mill sails, a toothed saw and a fired chimney distinguish the top-tier stalls.
SIGNS = ("""
..###.##..###
.#wiw#To##og#
#gwwp#T#ogwi#
.#ogw#mogww#.
..#oo#mgpp#..
...##HAA##...
...#oAgam#...
...##aaL##...
..#wpgbmop#..
.#wwgo#gogp#.
#iwgo#e#pwgo#
#go##Ee#pwp#.
###.....###..
""", """
...##..###...
..#vi##ii#.#.
#.#vvivuu##v#
#ivvuuuuviiv#
#vu#boomb#us#
.#u#ogwgo#u#.
.#u#ggAgg#us#
#vu#ogwgo#su#
#su#booom#su#
#vvvuusssvu##
.#s#vusssu#..
...#u##us#...
...##..##....
""", FLUE)

BADGES = ("""
....###....
..##AHA##..
##AHHAaaL##
#HAahhhhaL#
#ahL#A#LhL#
##LAHHAaL##
#HAahhhaaL#
#ahL###LhL#
.##.....##.
""", """
....###....
##..#w#..##
#w##Hgh##g#
#Hg#Agahga#
#Agggoggaa#
.aAgogogaL.
.#hhaaaah#.
.#wggggaa#.
..#######..
""")


def stall(put, gold, index):
    for x in (1, 25):
        put(x, 13, ".### #AAh# #hgh# #Awg# #ago# #hhh# .###")
    put(3, 22, "#AAAAah# #hhhLLL# #a# #h# #a# #h#")
    put(20, 22, "#AAAAah# #hhhLLL# .....#a# .....#h# .....#a# .....#h#")
    put(3, 7, ".### #HAa# #aTa# #Lah# .#h# ..#")
    put(23, 7, ".### #AAa# #aTa# #Lah# .#h# ..#")
    if gold:
        put(10 if index != 2 else 19, 0, SIGNS[index])
        put(10, 25, "HAahhhhhhha AHAAAAAahah hhhhLLLhhhL")


def atlas():
    image = [["."] * 256 for _ in range(297)]
    palette = {".": (0, 0, 0, 0)}

    def panel(left, top, width, height, accent, grade):
        colors = {**BASE, **dict(zip("eEFT", accent)), **dict(zip("LhaAH", METALS[grade]))}
        for color in colors.values():
            palette[color] = (*bytes.fromhex(color), 255)

        def put(x, y, grid, flip=False):
            rows = grid.split()
            span = max(map(len, rows))
            assert 0 <= x <= width - span and 0 <= y <= height - len(rows)
            for dy, row in enumerate(rows):
                for dx, key in enumerate(row):
                    if key != ".":
                        offset = span - 1 - dx if flip else dx
                        image[top + y + dy][left + x + offset] = colors[key]

        return put

    for grade in range(2):
        for side, shades in enumerate(SIDES):
            for i, draw in enumerate((hall, barracks, mine, tower)):
                put = panel(64 * i, 56 * (2 * grade + side), *SIZES[i], shades, grade)
                draw(put, grade)
        for i, tones in enumerate(TONES):
            put = panel(32 * i, 224 + 32 * grade, 32, 32, ("211b32", *tones), grade)
            stall(put, grade, i)
        put = panel(11 * grade, 288, 11, 9, SIDES[0], grade)
        put(0, 0, BADGES[grade])
    return png_bytes(image, palette=palette)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = atlas()
    if args.check:
        from export_pack_graphics import read_png
        if not OUTPUT.exists() or read_png(OUTPUT) != read_png(data):
            parser.error(f"{OUTPUT} differs from the village upgrade sprites")
    else:
        OUTPUT.write_bytes(data)
