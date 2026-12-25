#!/usr/bin/env python3
"""Complete hand-drawn village buildings, trade posts and merchants for levels 2 and 3."""
import argparse
from pathlib import Path

from draw_building_sprites import Drawing
from draw_village_trade import COLORS, TONES, CARGO
from pixel_png import png_bytes

ASSETS = Path(__file__).resolve().parents[1] / "assets"

# Same light, stone, wood and faction colours as camp_buildings.png.
BASE = {"#": "211b36", "d": "39344f", "s": "575373", "b": "50283b", "m": "884138",
        "o": "f28a3c", "g": "ffc552", "w": "ffebaf", "p": "f2bf82", "i": "fffff1",
        "u": "88a0b7", "v": "bbdeda", "q": "ba8c73", "r": "8f787b",
        "W": "bc5933", "V": "245639", "G": "4c933e", "P": "c2ec62", "B": "90cc55"}
SIDES = (("14344e", "126174", "15a498", "63e1b4"), ("501937", "8e193f", "d93646", "ff7851"))
METALS = (("39344f", "575373", "88a0b7", "bbdeda", "eafff6"),
          ("50283b", "884138", "dc6d32", "ffc552", "ffebaf"))
SIZES = ((58, 52), (46, 38), (46, 36), (36, 46))

# Rows are separated by whitespace. A dot leaves the underlying paint visible.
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


WINDOW = """
..####..
.#wpom#.
#woogoW#
#oggwgo#
#boombo#
#wwbggo#
#wgbgoo#
#goboom#
#LhLLhL#
#AAaahh#
.######.
"""
DOOR = """
....#####....
...#HAAAah#..
..#HahLhaah#.
.#Aahoopmhah#
#AhLopmmombh#
#a#gpmbgombh#
#h#oWmbWombh#
#a#mmhbhhbbh#
#a#WggmWgbbh#
#h#ommbmmbbh#
#A#hLLbhLLbh#
#L#WWmbmmbbL#
#h#########h#
#AhaaahhhhhL#
"""
FLAG = """
###..######
#w###TTTTFE##
#o#TTFggFEEEE#
#p#TFFgwgFEE##
#m#TFFggFEE##
#p#FEEEeeEee##
#m######eeeee#
#b#....######
#o#
#m#
"""
SHRUB = """
...GG..
..GPBGG..
.GPBGVPB.
PBGBGGGVG
VGVVGGVVV
"""

class Plan(Drawing):
    """Strokes and pixel grids share the same local coordinates and palette."""

    def face(self, color, *points, edge="#"):
        super().face(color, *points, edge=edge)

    def put(self, x, y, grid, flip=False):
        rows = grid.split()
        span = max(map(len, rows))
        assert 0 <= x <= len(self.rows[0]) - span and 0 <= y <= len(self.rows) - len(rows)
        for dy, row in enumerate(rows):
            for dx, key in enumerate(row):
                if key != ".":
                    self.rows[y + dy][x + (span - 1 - dx if flip else dx)] = key


def hall(d, gold):
    # Vaulted two-storey guildhall, upgraded to a keep between two round towers.
    d.face("s", (1, 39), (32, 33), (55, 37), (55, 43), (30, 51), (2, 45))
    d.face("q", (2, 39), (27, 35), (54, 38), (31, 48), (2, 43), edge="r")
    d.line("w", (4, 43), (30, 49), (49, 42))
    d.line("r", (11, 45), (11, 47))
    d.line("d", (40, 46), (40, 47))
    d.face("p", (6, 20), (31, 26), (31, 47), (6, 41))
    d.face("r", (31, 26), (50, 20), (50, 40), (31, 47))
    d.line("w", (7, 32), (18, 35), (18, 42))
    d.line("q", (7, 36), (20, 39))
    d.line("q", (9, 40), (17, 42))
    d.line("s", (34, 43), (49, 38))
    d.line("s", (34, 38), (49, 33))
    d.line("w", (7, 40), (7, 26))
    d.put(8, 28, WINDOW)
    d.put(40, 28, WINDOW)
    d.face("e", (1, 21), (18, 8), (34, 7), (55, 21), (55, 25), (31, 34), (2, 26))
    d.face("F", (2, 21), (18, 8), (32, 8), (31, 30), edge="E")
    d.face("E", (32, 8), (54, 21), (32, 30), edge="e")
    d.line("T", (2, 21), (19, 9), (31, 9))
    d.line("E", (6, 19), (27, 24))
    d.line("E", (12, 15), (30, 18))
    d.line("T", (9, 19), (13, 20))
    d.line("T", (16, 15), (19, 16))
    d.line("F", (34, 13), (43, 16), (51, 21))
    d.line("e", (34, 22), (45, 18))
    d.line("e", (43, 23), (49, 21))
    d.line("H", (3, 23), (31, 31))
    d.line("a", (32, 31), (53, 23))
    d.line("h", (4, 25), (31, 33), (52, 25))
    d.put(7, 11, """
........TFF.TFF.EeFF
.......FFEEFFEFFEeeeFF
....TTFFE..d.E.F.FEEeFe..
.....FFE.EFF..FT.FEEFE.FFE
...FF...EFF..EEFEe.e..EFFFe
.E..EFFTE..EEFEF.F..E.eFFEFE..
.TFFEEFEFEEFF.FEeEF.FEF.EeFFEF
FF.F..EEFFE.FEEEF.E.FFFFeFF....
""")
    d.line("E", (17, 10), (28, 12))
    d.line("T", (12, 14), (26, 17))
    d.line("T", (8, 18), (18, 21))
    d.line("F", (34, 24), (51, 20))
    d.line("E", (37, 26), (50, 22))
    d.put(38, 17, "eF.Ee... e.E.E.F. .FFeE.FE.. FEEE..eE.e. .e.e.F.E...")
    d.put(10, 22, "ETFFEETFFFFEFT e.F.EF.E.TF.Ee .FE.E.F.F.EFFE")
    d.put(10, 39, "..q.ww..q. qqqwqqqqpp .w.q...w..")
    d.put(35, 38, "s..q.s rrrsss ...srrq ss....")
    d.put(24, 0, FLAG)
    d.put(14, 26, PENNANT)
    d.put(36, 26, PENNANT)
    d.put(22, 33, DOOR)
    d.put(2, 39, SHRUB)
    d.put(46, 37, SHRUB)
    if gold:
        for x in (2, 43):
            d.face("q", (x+1, 18), (x+11, 18), (x+11, 38), (x+6, 40), (x+1, 39))
            d.line("p", (x+2, 19), (x+2, 37))
            d.line("s", (x+10, 19), (x+10, 37))
            d.put(x, 6, SPIRE)
            d.put(x+1, 22, PENNANT)
            d.put(x+1, 32, "#AAhaahhhL# #hLbbmbbLL# #g#gg#gbhh# #p#oo#obdh# #h#mm#mbhL# #AAAAahhhL# #hLLhhhLLL# .#########")
        d.put(1, 38, SHRUB)
        d.put(47, 36, SHRUB)
        d.put(19, 10, """
........#####
......##HAAAa##
....##HhTTFEEah##
...#HaTFTFFFEEeah#
..#AaTTFEFFEEEeeah#
.#AaTFFFEFFEEEeeeah#
#HAAAhhaahhahhhhhaaL#
#hhL#wwwwgbboooobLLh#
.#ph##wwpgbgooob#hs#
.#pg##gogobgooo##hs#
.#wg##ooooWgooo##hs#
.#gg##oooommmmm##hs#
.#AAAhaaaaaahhahhaL#
.###################
""")
        d.put(22, 23, """
#HAAAhhaahhAA#
#ahLTTFFFEeLa#
.#ahTFFwFEEh#
..#aTFwggFEh#
..#aFwgogoEh#
..#aFwgggoEh#
...#hFgogEh#
....#hFEEh#
.....#hah#
......###
""")
    else:
        d.put(21, 14, CUPOLA)
        d.put(26, 30, "##### #HTa# #TFE# #LhL# .###")


def barracks(d, gold):
    d.face("s", (1, 26), (22, 22), (44, 26), (44, 32), (26, 37), (1, 32))
    d.line("q", (3, 30), (26, 35), (42, 30))
    d.face("p", (4, 14), (26, 20), (26, 34), (4, 29))
    d.face("r", (26, 20), (40, 16), (40, 29), (26, 34))
    d.line("w", (5, 23), (21, 27))
    d.line("m", (6, 28), (23, 32), (39, 28))
    d.line("b", (14, 20), (14, 29))
    d.line("q", (30, 28), (39, 25))
    d.put(30, 18, WINDOW)
    d.face("e", (1, 15), (12, 3), (33, 7), (43, 16), (42, 20), (26, 24), (1, 19))
    d.face("F", (2, 15), (12, 3), (34, 7), (26, 21), edge="E")
    d.face("E", (34, 7), (43, 16), (26, 21), edge="e")
    d.line("T", (2, 15), (12, 4), (28, 7))
    d.line("E", (7, 11), (27, 16))
    d.line("T", (4, 15), (26, 20))
    d.line("F", (32, 15), (38, 13))
    d.line("H", (2, 17), (25, 22))
    d.line("a", (26, 22), (42, 17))
    d.put(4, 13, ".E..EEFET.F ...FF.F..EF ...T.EFFT.E")
    d.put(16, 8, "FE.T.FFFFTEEF TFE.FT..FFE.E .FE.EFF.FE.F.E ..EFFE.E.FF.E .F.EF.E.FEE .FFFFFEE.FE")
    d.put(20, 17, "E.ETFFTF .FEFEFE ...E.E")
    d.put(32, 13, ".F.F.eE .E.e.EEE eFE.FEEEF E.e.F..ee E...Fe.e")
    d.put(28, 0, FLUE)
    d.put(5, 19, PENNANT)
    d.put(16, 21, DOOR)
    d.put(10, 6, BLADES)
    d.put(1, 27, SHRUB)
    d.put(36, 26, SHRUB)
    if gold:
        d.put(1, 0, FLAG)
        d.put(0, 9, RAMPART)
        d.put(32, 13, BOILER)
        d.put(12, 17, "#HAAAAAAhahhLL# #aLLhLLLLhhLLh# ..#ahhALhah# ..#LaaaaaaL#")
        d.put(29, 26, "###.###.###.### #A#.#A#.#h#.#h# #pg##pp##qq##m# #aAAaahhaahhaL# #m#.#o#.#o#.#b# ###.###.###.###")
    else:
        d.put(29, 21, "#hAAAahhhh# #hLhhhhLLL#")


def mine(d, gold):
    # The rail mouth stays below the gantry so the moving ore cart clears it.
    d.face("b", (1, 27), (10, 18), (40, 20), (44, 29), (32, 34), (15, 35), (5, 32))
    d.face("r", (2, 26), (3, 18), (12, 8), (22, 5), (29, 7), (41, 15),
           (43, 23), (39, 29), (24, 31), (7, 30))
    d.face("q", (5, 19), (14, 9), (21, 6), (27, 9), (20, 14), (16, 13), edge="")
    d.face("s", (27, 9), (39, 15), (42, 24), (36, 29), (28, 30), (32, 19), edge="")
    d.line("p", (5, 18), (13, 10), (20, 7))
    d.line("p", (21, 12), (25, 11))
    d.line("d", (31, 13), (36, 17), (41, 18))
    d.line("d", (40, 22), (38, 24), (35, 23))
    d.put(13, 9, ".wq..pqww.r .qpp.wqqs.. p.sqqr..rq")
    d.put(0, 8, VEIN)
    d.put(2, 26, SHRUB)
    d.put(35, 26, SHRUB)
    d.face("#", (10, 31), (10, 16), (19, 12), (28, 15), (31, 29), (24, 30))
    d.line("m", (12, 26), (28, 26))
    d.line("W", (9, 32), (28, 32))
    d.line("o", (8, 34), (29, 34))
    d.line("w", (19, 25), (11, 34))
    d.line("m", (20, 25), (12, 34))
    d.line("q", (25, 25), (18, 34))
    d.line("b", (26, 25), (19, 34))
    d.put(11, 17, "#bd.dbbbbbd.dd# #bd#########bd# #md#.......#bd# #bb#.......#bb# #bd#.......#dd# #dd#.......#bb# #bd#.......#bd# #dd#.......#dd#")
    d.put(17, 17, "### #o# #w# #g# ###")
    d.put(7, 13, """
..#########################
.#HAAAhhahhAAAAhaaaaaaahhaL#
#AhhLLLhaLLLLLhhLLLhhLLLLhL#
#hooooW#mmmmmmWWmmmmmm#mmaL#
#aLppgm################bmah#
#LhobW#...............#aahL#
#hgm#.................#bobL#
#agh#.................#gmbh#
#ahh#.................#mmmL#
#ooo#.................#mbmL#
#mgm#.................#mogL#
#mhb#.................#mbbL#
#AAa#.................#ahhL#
#LLL#.................#mmmh#
#pom#.................#hLLL#
#ahh#.................#maLh#
#LLh#.................#mbbh#
#####.................######
""")
    d.put(7, 20, LANTERN)
    if gold:
        d.put(10, 0, """
....#######################
...#HAaaaaHHAAAAaaaahhahhaL#
..#AhhLLLLhhLLLhLLLhLLLhhLL#
.#AooooWWmWWmmbWbbWWmbbmbbL#
#ah######hmh###b#######bahL#
#o#....#hghh#..b....##mbbha#
#b#...#hghh#...b...#gmbbmaL#
#o#..#hghh#..#####.###..maL#
#b#.#hghh#...#AAA#......haL#
#o##hghh#....#hhh#......maL#
#b#hghh#......###.......maL#
#ahghh#.................haL#
#haah#..................hhL#
#LLL#...................hLL#
""")
        d.put(29, 6, VEIN)
        d.put(31, 20, LANTERN)
        d.put(35, 18, "###.###### #AAh#HAhh# #ohh#hmhb# #ahh#ommb# #Lhh#ohhb# #AAAhAAAa# #LLLhLLhh# .########")
    else:
        d.put(23, 3, VEIN)
        d.put(30, 18, PENNANT)


def tower(d, gold):
    d.face("s", (2, 37), (14, 31), (33, 35), (33, 40), (21, 45), (2, 42))
    d.line("p", (4, 40), (20, 43), (30, 39))
    d.face("p", (5, 12), (20, 18), (20, 42), (5, 40))
    d.face("r", (20, 18), (30, 12), (30, 37), (20, 42))
    d.line("w", (6, 20), (6, 38))
    d.line("q", (6, 32), (19, 35))
    d.line("q", (6, 28), (19, 31))
    d.line("s", (21, 39), (29, 35))
    d.put(21, 25, WINDOW)
    d.put(8, 31, "..##### .#bppom# #ogmbmo# #bmobmb# #ahhhha# #bgommm# #gmmmbb# #ahhhhL# #obommb# ########")
    d.face("d", (1, 11), (17, 7), (34, 11), (32, 18), (20, 22), (3, 18))
    d.line("a", (2, 14), (20, 19), (33, 14))
    d.put(6, 21, "wppq ..pq .w.q qq.q wppw ..qp .pqw ..qq wwww .qqp ww.q")
    d.put(16, 31, "..q.rs .qqprr ...pss ..wqrq .qqprs ww.qsr ...qsq qqqprr pwwwrq qqpqss")
    d.put(23, 21, "...qrrq .rrss.s ss...rr ....qrr")
    d.put(0, 4, RAMPART)
    d.put(24, 4, RAMPART, flip=True)
    d.put(11, 20, PENNANT)
    d.put(1, 36, SHRUB)
    d.put(25, 34, SHRUB)
    if gold:
        d.put(0, 3, SPIRE)
        d.put(25, 3, SPIRE)
        d.put(10, 0, CUPOLA)
        d.put(11, 15, "#HHAAAahhhLL# #LLLLhhhhhhL# #g#gg#og#ohh# #o#oo#ob#bhh# #LLLhhhLLLLL#")
        for x in (3, 28):
            d.put(x, 20, "#AhL# #gpL# #wmL# #abL# #hbL# #AbL# #phL# #ohL# #gpL# #qwL# #omL# #abL# #gpL# #ahL# #LhL# #AAa# #LhL# #####")
    else:
        d.put(14, 0, FLAG)
        d.put(9, 9, "####..####..##### #Aah##HAaL##ahha# #wph##pgah##maah# #pwpggpphhhmmahh# #AAAAAAAaaahhhhL# #LLhLLhhLLLhLLhL#")
        d.put(14, 15, ".##### #agpoh# #hwoom# #aoooh# #LLhhL#")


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

# Both roads and idle poses use the same facing, ground and freight anchors as
# the first travelling merchants. The pack, staff and cloak follow each stride.
TRAVEL_COAT = """
....#######
...#TTTTEEg#
..#TTEEEegt#
.#TTEEgeoee#
.#EegyoEeee#
#eeggoeeett#
#eogbbbbyym#
#Eebbmbbbdm#
#TTEEeeeeeb#
.##########
"""
GUILD_COAT = """
...#########
..#wgggTTTtg#
.#gygTEEEEEo#
#tmTEEmgtoeE#
#oyEEgtoeeeE#
#tTeemoeEtey#
#eEbbgggbbbt#
#Eebbgwgbmbm#
#EgTEeeoEeeb#
#ogTTttggtgm#
.###mmm#####
"""
HATS = ("""
....##########
..##TTTTTTTEEE##
.#TTEEETEETTEEEE##
#TTEEEEEEETEEEeeeE#
#EeeEhEeeEEEEEeede#
.#eegwgggttttttte#
..##tgogooommmoo#
...#TEeeeeeeeEEEE##
...#gggggggttttttto#
....#bbmmmbbbbbb###
""", """
.......########
......#TTTTTTEEg#
.....#TTEEEETEEE#
....#TTEgeeeEEEeg#
....#TEEgggeeeegm#
##..#EEEEoggttgoE#..##
#g##TTEEEeeeggeeE###g#
#ogwgggwgwwggggggggto#
.#ggtTEETEEEEEEeertt#
..#TEeeeeeeegggttto#
...##bmbbbbmbbbb###
""")
PACKS = ("""
.##########
#AbbAAAAahh#
#HaahAAAAhh#
#hmboooooob#
#muoggggtom#
#obmAAaamoo#
#omobmmobbb#
#hobmAAaabb#
#bobggtbbmb#
#Abmbbbbbbd#
#AaaaahhLLL#
.##########
""", """
.###########
#ogwggwggtto#
#tgTEeTTEebb#
#gtEEtTEeeem#
#omhoobobbbb#
#AgAAAAhAaaL#
#gogteEoootb#
#oTEwggoEEnm#
#mgEogmoEemb#
#AgahammAaom#
#ggtooogttmh#
#mmmmmbbbmbd#
#AHAAAAaaaah#
.###########
""")
DECOR = ("""
..w.gg.wg
wg.gwgtgt
.gygtgyy
..owyyg
...toyv
..votp
""", """
..###
.#AgA##
.#AaAHh#
.#AbbhL#
.##m###
.#om#
.#gb#
#ob#
""", """
..###..##
.#wga##ig#
#ghghghgha#
#Ahwwhggah#
.##hgggh##
..#omh##
.#tb#
#ob#
""")
CLASP = """
.###
#iAa#
#Aim#
#ahL#
.###
"""


def merchant(d, gold, route, frame):
    still = frame >= 8
    step = ((4, 0), (2, 0), (0, 0), (-2, 0), (-4, 0), (-3, -1), (0, -2), (3, -1))
    bob = (0, 1, 0, 0, 0, 1, 0, 0, 0, 1)[frame]
    arm = 0 if still else (-2, -1, 0, 1, 2, 1, 0, -1)[frame]
    for near in (False, True):
        dx, dy = ((-2 if near else 2), 0) if still else step[(frame + (0 if near else 4)) % 8]
        boot = " #bomto# #mmobb#" if near else " #bmmmb# #dddbb#"
        d.put(14 + dx, 23 + dy, ".### #adb# #aab# #mmb#" + boot + " ######")
        if near:
            d.put(14 + dx, 25 + dy, "#Aah# #mbg#")
    if gold:
        d.put(4, 17 + bob, ".###### #ggtoee# #TyTEeee# .#TTEeee# .#TEeedd# #TTeee## #ggttto# .######")
        d.put(3, 21 + bob, ".#mgEeeE#. #mgEeeeeEe# #TTEeeeTTe# #mgTTEeTTe# #wwwwggggto# .##########")
        d.put(2, 11 + bob, PACKS[1])
    else:
        d.put(3, 11 + bob, PACKS[0])
    x = 22 - arm
    d.put(x, 15, ".#b# .#o# .#o# .#o# .#m# .#m# .#o# .#m# .#m# .#o# .#m# .#m# .#m# .#a# .#h#")
    d.put(x-1, 11, ".### #HAa# #Tha# #TaL# .#a#")
    if gold:
        d.put(x-2, 8, "..### .#TgA# #TTEEa# #HTTEh# #aAAaL# .#hhL#")
    d.put(x-4, 16+bob, "### #Eee### #eeeuun# .#gebhn# ..##bb#")
    d.put(11, 16+bob, GUILD_COAT if gold else TRAVEL_COAT)
    d.put(12, 11+bob, "#bbkkuuuk# #bknuu#uu# #bkuuw#uk# .#knnuugn# ..#dkuukn# ..#TTeeh# .#eTTEEE# .#eyggyo#")
    d.put(5 if gold else 6, (1 if gold else 2) + bob, HATS[gold])
    if gold:
        d.put(7, bob, "### #wgg## #Ttwwg# .#Tggt# ..#TTE# ...#Tg# ....#t#")
        d.put(5, 11+bob, "######## #gwgttgo# #oeEeEem# #TTEEEeg# #gttttmo# .#######")
    d.put(14 if gold else 11, (1 if gold else 2) + bob, DECOR[route])
    d.put(12 + arm, 18+bob, ".### #TTE# #EEe# #eed# #Aah# #uun# .###")
    if gold:
        d.put(11 + arm, 16+bob, ".#### #wggto# #gTTto# #geeeo# #moom#")
    else:
        d.put(11 + arm, 16+bob, ".#### #HAaaL# #aAhhL# #hEeh#")


def stall(d, gold, index, blink):
    # Stone footing and recessed timber shop, below a two-gabled canopy.
    d.face("a", (1, 26), (29, 26), (30, 29), (1, 29))
    d.face("b", (3, 8), (28, 8), (28, 27), (3, 27))
    d.face("d", (4, 10), (27, 10), (27, 24), (4, 24))
    d.put(3, 14, "#tom# #toh# #mbb# #hgh# #tob# #tom# #tob# #hgh#")
    d.put(24, 14, "#tom# #toh# #mbb# #hgh# #tob# #tom# #tob# #hgh#")
    d.put(0, 4, """
.......##################
......#HAAAAAAaAAAAaaahah#
.....#TTTTTTEEEETTTEEEEEee#
....#TTEEETEEETEEETEEEEEeee#
...#TTTTEEEETTEETEEEETEEeeee#
..#TTTEEEETEEEEEEETTEEEEEeEEe#
.#TTTEETTTEEETEEETEEEEEEeeeEee#
#HAAAAhhAAAaaaaaAAhhaaaahaahhhL#
#ahhhhhhhhaaaaaaaaaahhhLLhLLLhL#
.#EEeeeEEEeeeeeEEeeeeeEEeeeeee#
..##e#d##e#d##e###e#d##e#d##e#
...##...##...##..##...##...##
""")
    d.put(0, 20, """
..############################
.#wwggggttttotttttttootooooomb#
.#ohAahhommmmbmmbmoommoahhaLbm#
.#hmmbbmoomobmbbmbmobobmmmmmbb#
.#mbmmmbbmbmmmbbmbmmmbbmbmmmbb#
.#bmbbbbbmmmbbbbbmbbbmbmbbbbbd#
.#AhhAAaaahhhahhhhaahahhhahhhL#
.#LLhLLhLLLLLLhhLLLhhLLLhLLhLL#
..############################
""")
    d.put(9, 12, ".####. #tggtm# #bndun# #bku#u# .#kku# #TTeeE# #Eeetg# #eeEte#")
    if blink:
        d.put(13, 15, "u")
    d.put(4, 16, CARGO[index+1])
    d.put(17, 15, CARGO[index+1])
    d.put(11, 21, "########## #HEEEEEEh# #AEEeeEeh# #hEEEEeeL# ##########")
    d.put(12, 19, CARGO[index+1])
    for x in (0, 26):
        d.put(x, 12, ".### #AAh# #hgh# #Awg# #ago# #hhh# .###")
    for x in (2, 24):
        d.put(x, 22, CLASP)
    if gold:
        d.put(2, 2, "....################## ...#AAahaAAaahhaaaaaah# ..#TTEETTTEEETEEETEEEee# .#TTEETEETTEEEEEEETeeeee# #AAAhAAAaAAaAaaaahhhhaaaL#")
        d.put(1, 2, ".### #Hah# #TTE# #TEe# #AAh# #www# #ahh#")
        d.put(26, 2, ".### #Hah# #TTE# #TEe# #AAh# #www# #ahh#")
        d.put(10 if index != 2 else 16, 0, SIGNS[index])
        if index == 2:
            d.put(7, 3, CARGO[3])
        elif index == 1:
            d.put(3, 4, "#wpgm# #ttmo# #mbmb#")
            d.put(23, 4, "#wpgm# #ttmo# #mbmb#")
        d.put(1, 18, "#HAAh# #hALh# #gmoL# #wggL# #omhL# #ombL# #hghL# #AAAa# #LLLh#")
        d.put(25, 18, "#HAAh# #hALh# #gmoL# #wggL# #omhL# #ombL# #hghL# #AAAa# #LLLh#")
    else:
        d.put(11, 0, "########## #HAaahaaL# #aEEeeEeh# #hEETEEeL# #hEEEEEeL# #hEEEEeeL# #hEEEEeeL# #AAAaaahh# #LhhLLLhL# ##########")
        d.put(11, 1, CARGO[index+1])


class Sheet:
    def __init__(self, width, height):
        self.pixels = [["."] * width for _ in range(height)]
        self.palette = {".": (0, 0, 0, 0)}

    def paste(self, left, top, plan, colors):
        for color in colors.values():
            self.palette[color] = (*bytes.fromhex(color), 255)
        for y, row in enumerate(plan.rows):
            for x, key in enumerate(row):
                if key != ".":
                    self.pixels[top+y][left+x] = colors[key]

    def encode(self):
        return png_bytes(self.pixels, palette=self.palette)


def buildings():
    sheet = Sheet(256, 224)
    for grade, metal in enumerate(METALS):
        for index, draw in enumerate((hall, barracks, mine, tower)):
            d = Plan(*SIZES[index])
            draw(d, grade)
            for side, shades in enumerate(SIDES):
                colors = {**BASE, **dict(zip("eEFT", shades)), **dict(zip("LhaAH", metal))}
                sheet.paste(64 * index, 56 * (2 * grade + side), d, colors)
    return sheet.encode()


def traders(grade):
    sheet = Sheet(384, 108)
    for route, shades in enumerate(TONES):
        colors = {**BASE, **COLORS, "k": COLORS["h"], **dict(zip("eET", shades)), **dict(zip("LhaAH", METALS[grade]))}
        for frame in range(12):
            d = Plan(32, 32)
            if frame < 10:
                merchant(d, grade, route, frame)
            else:
                stall(d, grade, route, frame == 11)
            sheet.paste(frame*32, route*32, d, colors)
    for index, goods in enumerate(CARGO):
        d = Plan(12, 12)
        # At runtime the cargo anchor is nine rows above the pack rim.
        d.put(1, 8-len(goods.split()), goods)
        d.put(1, 7, "#gttotttm# #mmmmmmmb# .########")
        sheet.paste(12*index, 96, d, COLORS)
    return sheet.encode()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    for name, data in (("village_levels", buildings()), ("village_trade_2", traders(0)), ("village_trade_3", traders(1))):
        output = ASSETS / (name + ".png")
        if args.check:
            from export_pack_graphics import read_png
            if not output.exists() or read_png(output) != read_png(data):
                parser.error(f"{output} differs from the village upgrade sprites")
        else:
            output.write_bytes(data)
