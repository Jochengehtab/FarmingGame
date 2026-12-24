#!/usr/bin/env python3
"""Hand-pixelled village greetings. Keep clothes, equipment and feet from the walking sheets."""
import argparse

from export_pack_graphics import ASSETS, extract, packed, read_png

OUTPUT = ASSETS / "roster_friends.png"
# Outline, cuff, sleeve and sleeve shadow, sampled from the corresponding side views.
COATS = (
    ("201934", "e98142", "af6147", "654144"),
    ("211a36", "35cda4", "128e87", "175871"),
    ("211a36", "ff6838", "ec3844", "aa223f"),
    ("211a36", "5cd4eb", "278dcc", "285397"),
    ("211a36", "ce69e6", "8b44bd", "5a2c83"),
)
# Left-facing arm cels. The sleeve meets the shoulder at (25,43).
# Palm centres are also the attachment points in friendly_gestures.cpp.
ARMS = (
    (18, 42, ".....###. ....#chs# ...#hss## ..#hs##.. .##c#.... #Yo##.... .##......"),  # low
    (19, 42, "....#### #..#chs# #Y#hss## #o#cs##. .####..."),  # cradle
    (15, 41, ".#.....###.. #Y###.#chs#. #YYocchss##. .##ssss##... ...####....."),  # offer
    (15, 36, ".##........ #YY#....... #Yo#....... .#c#....... .#sh#...... ..#sh#####. ...#shhscs# ....####ss# ........##."),  # throw
    (14, 34, "..#......... .#Y#........ #YYo#....... .#Yoc#...... ..##cs#..... ....#sh#.... .....#sh#... .....#ss###. ......#shhc# .......##ss# .........##."),  # wave out
    (16, 32, "..#....... .#Y#...... #YYo#..... #YYo#..... .#oc#..... ..#c#..... ..#sh#.... ...#sh#... ...#sh#... ....#sh##. ....#shhc# .....##ss# .......##."),  # wave up
    (18, 33, "...#.... ..#Y#... .#YYo#.. .#YY#... .#oc#... .#cs#... .#sh#... .#sh#... .#ssh##. ..#shhc# ...##ss# .....##."),  # wave in
    (15, 33, ".##........ #YY#....... #Yo#....... .#c#....... .#sh#...... ..#sh#..... ..#sh#..... ...#sh#.... ....#sh###. .....#shhc# ......##ss# ........##."),  # hold aloft
    (18, 36, "...###.. ..#YYo#. .#co##.. .#sh#... .#sh#... .#ssh##. ..#shhc# ...##ss# .....##."),  # salute
)
# The final row contains props centred on (32,32).
PROPS = (
    ".....d.gg ....d.gg. .###d###. #RwwRrrR# #RwRRrrr# #RRRrrra# .#rrraa#. .#aarra#. ..##.##..",
    "....t.... ....t.... ...twt... ..twwwt.. ttwwwwwtt ..twwwt.. ...twt... ....t.... ....t....",
    "...y... ...w... ..ywy.. ywwwwwy ..ywy.. ...w... ...y...",
    "..t.. .twt. twwwt .twt. ..t..",
    ".y. ywy .y.",
    ".t. twt .t.",
    "..#...#.. .#p#.#p#. #pwp#ppr# #ppppprr# .#ppprr#. ..#prr#.. ...#r#... ....#....",
)


def stamp(cell, x, y, pattern, palette):
    for j, row in enumerate(pattern.split()):
        for i, ink in enumerate(row):
            if ink != ".":
                cell[j+y][4*(x+i):4*(x+i+1)] = bytes.fromhex(palette[ink]+"ff")


def pose(side, role, frame):
    cell = list(map(bytearray, side))
    if frame in (1, 2):
        # Dip the head at the neck. The weapon, shield, torso and boots stay planted.
        neck = 44 if role == 0 else 42
        # Below the hat brim, cut around the scarf, pick, sword and staff.
        brim, cut = ((41, 36), (39, 38), (37, 40), (42, 42), (36, 39))[role]
        for y in range(neck):
            edge = 46 if y < brim else cut
            cell[y][:edge*4] = bytes(edge*4)
        if role == 0:
            stamp(cell, 33, 41, "### #tt #tt", {"#": "201934", "t": "126177"})
        if role == 1:
            stamp(cell, 35, 39, "### #mm ###", {"#": "211a36", "m": "175871"})
        for y in range(neck):
            edge = 46 if y < brim else cut
            for x in range(10, edge):
                pixel = side[y][4*x:4*x+4]
                if pixel[3]:
                    dy = frame if x < 30 else frame-1
                    cell[y+dy][(x-frame)*4:(x-frame+1)*4] = pixel
    elif frame >= 3:
        # Remove the hanging sleeve, keeping the robe hem and the strap underneath.
        for y in (range(44, 47) if role == 0 else range(42, 50)):
            end = 26 if role == 0 or y >= 48 else 25
            cell[y][:end*4] = bytes(end*4)
        colors = dict(zip("#chs", COATS[role]), Y="ffed93", o="ffc751")
        if role == 0:
            colors.update(Y="ffc56c", o="e98142")
            stamp(cell, 23, 43, "#sh# .#s# ..#", colors)
        else:
            stamp(cell, 25, 44, "# # # #", colors)
        stamp(cell, *ARMS[frame-3], colors)
    return cell


def atlas():
    flower = read_png(ASSETS / "roster_flower.png")
    camp = read_png(ASSETS / "roster_camp.png")
    frames = []
    for role in range(len(COATS)):
        side = extract(flower if not role else camp, 0, (2 + 6*max(0, role-1))*64, 64, 64)
        for index in range(3+len(ARMS)):
            frames.append(pose(side, role, index))
    palette = dict(zip("#Rrawdgtyp", ("351d39", "ff6946", "e33748", "932046", "ffffda",
                                       "77513e", "93e34c", "57f7e3", "ffca40", "ff849a")))
    for prop in PROPS:
        grid = [bytearray(256) for _ in range(64)]
        stamp(grid, 32-len(prop.split()[0])//2, 32-len(prop.split())//2, prop, palette)
        frames.append(grid)
    return packed(frames, 64, 64, 3+len(ARMS))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    data = atlas()
    if args.check:
        if not OUTPUT.exists() or read_png(OUTPUT) != read_png(data):
            parser.error(f"{OUTPUT} differs from the friendship sprites")
    else:
        OUTPUT.write_bytes(data)
