"""Hand-pixelled silver and gold gear for the nine village fighters.

All attachments are in local pixels relative to the original front pose.
The drawing follows the head cel independently of hands, spells and weapons.
"""
from collections import Counter
from functools import cache, lru_cache

from draw_roster_levels import frames


# Edge, specular, lit metal, metal, shadow, deep bevel.
METAL = {
    2: ('1b1836', 'fffef1', 'c5f9ff', '7cbddc', '476b9c', '30365d'),
    3: ('261639', 'fffddd', 'ffed85', 'ffbd38', 'd86728', '772949'),
}
# Gem glint, gem, lining, shade, enamel highlight and enamel.
CLOTH = {
    'hero':         ('fff1c4','ff7898','e63767','932052','bdeb54','209464'),
    'worker':       ('deffad','63f0ad','11978a','155469','fff69b','ff9243'),
    'blade':        ('ffdf73','ff7330','e62d3e','941342','fffcbd','ff9744'),
    'shield':       ('edffff','63e4ff','2783d8','253f90','aeffff','00c5e0'),
    'spark':        ('ffe1ff','db82ff','a442d5','542983','c8fff3','26e8cb'),
    'guard':        ('efdbff','ae8aca','794a9b','47255d','ffce65','ff503d'),
    'archer':       ('ecff93','90df4d','199260','14544e','ffed98','ff903c'),
    'enemy_worker': ('fffac1','ff8985','f33f5c','a32155','a4ffef','39c49b'),
    'marshal':      ('ffdc84','ff6532','c32447','75184e','fcaaff','ae53ef'),
}

# The inlays sit over existing cloth or leather. Excluding bare hands, faces,
# silhouettes and effects also keeps the greeting props in front of the armour.
LEATHER = frozenset(('754041', '994534', '402339', 'c96230', 'b25a3d'))
TEXTILES = {
    'hero':         ('654144','af6147','e98142','126177','2bb9a5'),
    'worker':       ('35cda4','128e87','175871','133955'),
    'blade':        ('ff6838','ec3844','aa223f','61173a','ffb150'),
    'shield':       ('5cd4eb','278dcc','285397','193052','adf9f8'),
    'spark':        ('ce69e6','8b44bd','5a2c83','352149','ffc5f4'),
    'guard':        ('785399','4c3066','b890c6','2e1f47','515781'),
    'archer':       ('6ece50','24965e','12675c','113d4a'),
    'enemy_worker': ('ff7869','f3435d','b62650','701d43'),
    'marshal':      ('ff6838','ec3844','aa304c','7a1d48','593051','701d43'),
}

# From the shoulder to the belt, a tabard about five pixels high.
DOUBLETS = {
    'hero':         'whm....mmd .hmg..egm. ..dhggmh.. ....mm.... .dmedgmd..',
    'worker':       'mm.......d .hm.....md .dm....md. ...hhgmd.. ....dd....',
    'blade':        'hm......hd .hmdddmmd. ..mRCRmd.. ...mRm.... .dhmmdms..',
    'shield':       'hmm....mdd mhhmmmmdmd .mdhggmds. ..dmhmds.. ...dmds...',
    'spark':        'h...e....m .h..g...m. ..mheghd.. ...mggd... ....dd....',
    'guard':        'mm......md .dm....md. ..hmddmd.. ...mggd... ...ddds...',
    'archer':       '.......whm ......hmd. ....hmm... ..hmm..... .mmd......',
    'enemy_worker': 'mm......hd .hmm...mm. ..dmeehd.. ...dggd... .hhmdmmmd.',
    'marshal':      'hmm....mmd .dhe..gmd. ..dmggmd.. ...dmm.... ...sds....',
}


@cache
def head_colors():
    # A tilted or bowed helmet can shift by several pixels while the feet
    # stand still. Match the cap's actual paint, ignoring outline and weapons.
    heads = {}
    for sheet in ('flower','camp'):
        for role, pixels, d, _, f in frames(sheet):
            if f:
                continue
            colors = {}
            for (x,y), ink in pixels.items():
                if -31 <= y < -18 and ink not in ('201934','211a36'):
                    colors.setdefault(ink, []).append((x,y))
            heads[role,d] = colors
    return heads


@lru_cache(maxsize=2)
def align(role, direction, sample):
    colors = head_colors()[role,direction]
    votes = Counter((x-u,y-v) for (x,y), ink in sample for u,v in colors.get(ink,())
                    if abs(x-u) <= 10 and -8 <= y-v <= 10)
    return votes.most_common(1)[0][0]


def dress(role, pixels, level, direction, sheet, clip, frame):
    if level == 1:
        return
    mirrored = direction == 5 and frame >= 11
    if direction == 5:
        direction = (0,1,3,4,3,1)[frame-7]
    facing = (lambda x: -1-x) if mirrored else (lambda x: x)
    sample = tuple(((facing(x),y),c) for (x,y),c in pixels.items() if y < -8 and abs(x) <= 24)
    dx,dy = align(role,direction,sample)
    # The tilted visor and the face do not always move by the same amount.
    eye = '342037' if role == 'hero' else 'fff9df' if role == 'marshal' else '18162c'
    if direction < 3 and role in ('hero','shield','enemy_worker'):
        for (_,y),color in sample:
            if color == eye and -20 <= y-dy < -13:
                dy = min(dy,y+(17 if role == 'hero' else 18))
    inks = dict(zip('#whmdsTRCAeg', METAL[level]+CLOTH[role]))
    gold = level == 3
    swim = sheet == 'swim'
    front = direction < 3
    brow = (0,-2,-4,-2,0)[direction]

    def stamp(x, y, grid, flip=False):
        for j, row in enumerate(grid.split()):
            for i, ink in enumerate(row):
                if ink == '.':
                    continue
                a = facing(dx+x+(-i if flip else i))
                b = dy+y+j
                if swim and not (-16 <= a < 16 and -28 <= b < 4):
                    continue
                if pixels.get((a,b)) != eye:
                    pixels[a,b] = inks[ink]

    def pair(offset, y, pattern):
        # Left and right outer crests, drawn from the outer tip inwards.
        stamp(-offset,y,pattern)
        stamp(offset,y,pattern,True)

    # The belt stays with the torso even while the head looks away.
    compact = role in ('hero','marshal')
    chest = -12 if compact else -13
    cloth = LEATHER.union(TEXTILES[role])
    bx = dx-(brow//2 if compact else 0)
    by = dy-(1 if swim and compact else 0)
    inlay = DOUBLETS[role] if front else 'hm......md .hm....md. ..hmgemd.. ...dmds... ....s.....'
    for j,row in enumerate(inlay.split()):
        y = by+chest+j
        for i, ink in enumerate(row):
            pos = facing(bx+i-5), y
            if ink != '.' and pixels.get(pos) in cloth:
                pixels[pos] = inks[ink]
    if gold:
        for pos,c in pixels.items():
            x,y = pos
            if not swim and -4 <= y <= -2 and c in ('b25a3d','af6147','aa304c','c96230'):
                pixels[pos] = inks['m' if y == -3 else 'd']
            if y in (-10+by,-9+by) and 6 <= abs(facing(x)-bx) <= 9 and c in cloth:
                pixels[pos] = inks['m' if y == -10+by else 'd']

    if role == 'hero':
        # The rose remains visible inside a fluted leaf circlet.
        if gold:
            pair(14,-30, '....###.... ...#TRR#... ...#RCC#... .##.CAAh... #TR#hmgg#.. #RRChmdmh#. .#CAghhhhd. ..#gdmmmdh. .#ehg#ddmdh .#hgggmhdmd ..##hmmmdsd ....#dsddsh')
            stamp(-5,-32, '....###.... ..##TRR##.. .#TTRRRRC#. #wTRCRCRCCh .hCRTRCRhd. ..RhCRRmd..')
        else:
            pair(13,-27, '..###..... .#TRR#.... .#hCC#.... ..#hmd#... ###.hmds.. #wh#hmds#. .#hegghhd. ..#ggghmd# ...#hmmhmh ....#ddssd')
        if front:
            stamp(brow-3,-22, '..###.. .#hRh#. #mRThm# .dsRsd. ..#m#..')
        else:
            stamp(-4,-23, '.hh...mm. .dhh.mmd. ..dhChd.. ...dAs...')

    elif role == 'worker':
        # A riveted hard hat, carbide lamp and sprouting green hatband.
        if gold:
            stamp(-8,-32, '.....######..... ...##whhhhmd##.. ..#whhmddmmmds#. .#whmdsRRsdmds# #hwmdd#CC#ddmds# #hmds#A##A#sddm# .mds#......#sdm. .ds.........#sd.')
            stamp(3,-34, '.....#### ...##TRe# ..#TRRCh# .#RRCChd# #TRCChd#. #RCAmd#.. #CAms#... .#ds#....')
        else:
            stamp(-8,-29, '....########... ..##hhhhhhdm##. .#wmmmddmhdmds# #hmdd#..#md#mds #md#....#h..sds .d..........sd.')
        stamp(-11,-22, '...hmmmdssssddmmmds.. whmmmmmdhmmmmdhmmmmddd .dsssddssdddssddssss.')
        if front:
            stamp(brow-3,-26 if gold else -25,
                  '..###.. .#whm#. #hwegh# #meggm# #mdgdd# .#dsd#. ..###..' if gold else
                  '.#####. #hhmmh# #hwegh# #meggd# .#mds#. ..###..')
        else:
            stamp(-4,-24,'#hRRRCCd# .#CCCAAs. ..AAhdA..')

    elif role == 'blade':
        # A swept wing on the helmet and a second fire-red plume.
        if gold:
            stamp(-3,-33, '......#######.... ....##whRRRRR##.. ...#whRRCCCCCCR## ..#hRRCCAAAA##CC# .#hRCChmddmm#.#A# #hCCmdsdmdd#...# #RCmd##..##.....')
        stamp(-7,-24,'...whm....... ..hmdhm...... .hm..dhm..... whmmmmdhmmmds .ddsssddmmdd.')
        x = (4,3,2,3,4)[direction]
        stamp(x,-29 if gold else -27,
              '.........##. .......##w# .....##whm# ....#whmd#. ...#whdd### ..#hmm#whm# .#hhddmds#. #hm#hddd#.. mhTRmms#... #mCCds#.... .#ms#......' if gold else
              '........##. ......##w# ....##whm# ...#whmd#. ..#hmds##. .#hddmhd#. #hmRmds#.. .#mds#....')
        if front:
            stamp(brow-2,-23,'.#h#. #hRh# #mCd# .#d#.')

    elif role == 'shield':
        # A deep blue sallet with articulated wing guards and a sapphire fin.
        if gold:
            stamp(-5,-33, '....###... ...#whm#.. ..#hTRmd#. .#hTRRCmd# .#mRRCCds# #hRCCAAmd# #mCAsdssd# .#sdhmsd#.')
        wing = ('..##.... .#wh#... .#hm#... #whmd#.. #hmhm#.. #mdhmd#. .#mdhm#. .#smddm# ..#smed# ...#hdg# ....#md#' if gold else
                '.##..... #wh#.... #mh#.... .#hm#... ##dhm#.. #wmdms#. .#hmds#. ..#mdgd# ...#ssd#')
        if direction in (0,4):
            pair(13,-30 if gold else -28,wing)
        else:
            stamp(12,-30 if gold else -28,wing,True)
        stamp(-8,-21,'..hmmmmmdmmddds. whmdmmdhmmdmdmdds .dsdssdsdsdsssss.')
        stamp(brow-2,-27, '.#hm# .#hm# .#md# .#md# #hdm# #meh# hmggd .dmd.')

    elif role == 'spark':
        # Bent felt cap with crescent finial, enchanted cord and star clasps.
        if gold:
            stamp(0,-33, '.......##### ......#whhd# .....#whm##. ....#whd#... ...#hmd#..#. ...#hmd#.#h# ...#mddd#hm# ..#Cmdhhmd#. .#RCAsddd#.. #hRRCA###...')
            stamp(-5,-27, '....wh.. .w...mhm .hh..#dd ..mm..m. ...dd...')
        else:
            stamp(3,-31, '....####.. ...#whhm#. ..#hmd#..# .#hmdd#.#h #dmmdd#hm# .#dmhmmd#. ..#sddd#..')
        stamp(-10,-23, '......hhhhhmmmmd.... ...hwmmdssdddddmmmd. .hhmd...ege..mmddshm mdsd.....g...dsssdsd')
        if front:
            stamp(brow+1,-26, '..##... .#wh#.. .#hm#.. #hegm#. mhgwgm# #mdgd#. .#md#.. ..##...')
        else:
            stamp(-3,-25,'..hh... .hmeh.. mdggdm. .dgd... ..d....')

    elif role == 'guard':
        # Forked war antlers, reinforced roots, red stone at the brow.
        if gold:
            pair(14,-32,'..##.... .#wh#... .#hm#... .#hm#.#. ##md##h# #hmd#hm# #mmmdms# .#mmds#. ..#dmmd# ...#hmm# ....#ds#')
        else:
            pair(13,-30,'.##.... #wh#... #hm#... #md#... .#md#.. .#hmd## ..#hmd# ...#hmd ....#sd')
        stamp(-7,-23, '...hhmdmdd.... .hmddsssdmmmd. whmdhhmdmmddmds .dmssdsdssdsdd.')
        if front:
            stamp(brow-3,-27 if gold else -25,
                  '...#... ..#w#.. ..#h#.. .#heh#. #hgggm# .#dgmd. ..#m#..' if gold else
                  '..###.. .#whm#. #hegdm# .#hmd#. ..#s#..')

    elif role == 'archer':
        # Forest hood with a feathered pin and inlaid leaf seams.
        if gold:
            stamp(2,-32, '........###.. .....###Te##. ...##TTRRhm# .##TTRRChm#. #eRRRChmd#.. .#RCChms##.. ..#Amd#ee### ..#md#eRRCh# .#md#TRCChm# #m#TRCAhmd#. d#RCAhmd#... .#Amd###....')
        else:
            stamp(3,-31, '.......###. ....###wh#. ..##whhmd# .#wheemd#.. #hegmd#... .dmd#..... md#.......')
        stamp(-8,-26,'....whhmmd. ..hwmddd... .hmmd...... hmds....... md......... d..........')
        stamp((2,1,-1,0,2)[direction],-25,'....hm# .##hmd# #whmd#. #megd#. .#md#.. ..#....')

    elif role == 'enemy_worker':
        # Metal cap edging, little companion mushrooms and spotted red enamel.
        if gold:
            stamp(-10,-32, '...####... ..#TRRC#.. .#TwRRRC#. #wTRCeeCA# #CRAACCAA# .#hdmmmd#. ...#wh#... ...#md#...')
            stamp(0,-31, '......###. ....##TRC# ...#TwwRCA# ..#RTCCAAC# ...#hmmmd#. ....#md#...')
        else:
            stamp(-8,-31, '...###... ..#TRR#.. .#TwRRC#. #RRCwACA# .#hmmmd#. ...#mh#..')
        stamp(-12,-22,'..wh.....hmmm.....hm.... .hmmhd..hmddmh..whmmms. hmmddmmmdsdddmhmmdddmmdd .dsssdsssdsssdsssdssss.')
        if front:
            stamp(brow+1,-24,'.###. #whm# #heg# #mgd# .#m#.')

    elif role == 'marshal':
        # Shadow horns leave the glowing face and spell core exposed.
        if gold:
            pair(14,-35, '##....... #w#...... #hm#..... #md##.... .#dhm#... ##sdmd#.. #ghsdmd#. #gsmsds#. .#gshmms# ..#shdmms ...#sgshm ....#dghd .....#smd ......#ss')
        else:
            pair(13,-33, '#....... #h#..... #mh#.... .#md#... ##dmd#.. #ghdms#. .#dssms. ..#gshm# ...#gsmd ....#hds .....#ds')
        pair(9,-23,'....hmd.. ..whmhd.. .hmmddhh. #hdgmdsdh .#dmds##d ..#s#....')
