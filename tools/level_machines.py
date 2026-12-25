"""Hand-pixelled equipment fitted to the moving parts of the three machines."""

# Raised edges, bevel, face, shadow, deep recess and outline. The charge
# indicators use the machines' own light colours, independent of the metal.
SILVER = dict(zip("WHMSDK", ("f2fff9", "cee7f0", "94b9d4", "537199", "374069", "211a36")))
GOLD = dict(zip("WHMSDK", ("fff9c6", "ffe274", "efad37", "b45b32", "73354a", "211a36")))


def stamp(pixels, metal, x, y, rows, keep=()):
    for dy, row in enumerate(rows):
        for dx, symbol in enumerate(row):
            pt = x+dx, y+dy
            if symbol != "." and pixels.get(pt) not in keep:
                pixels[pt] = metal[symbol]


def bee(pixels, metal, gold):
    # The five indigo points are the sting and the abdominal joints. The
    # cheek moves separately during the nectar, polish and dash poses.
    (x, y), _, (ax, ay), _, _ = sorted(pt for pt, v in pixels.items() if v == "515781")
    hx, hy = max(pt for pt, v in pixels.items() if v == "754041")
    brow = min(j for (i, j), v in pixels.items()
               if hx-8 <= i <= hx+1 and hy-11 <= j <= hy-4 and v == "f69435")
    # Keep the arcs that fly over the goggles in the charged shots.
    arc = ("285397", "adf9f8", "5cd4eb", "fff9df")
    if gold:
        # Forked electrodes and a hexagonal induction coil.
        stamp(pixels, metal, x-6, y-5, (
            ".KKKKK.....",
            "..KWHMKKK..",
            "....KMSSMK.",
            "...KKKDMSK.",
            ".KKQCKKHSK.",
            "QQCCCKKHMDK",
            ".KKQCKKMSK.",
            "...KKKDMSK.",
            "....KMSSMK.",
            "..KWHMKKK..",
            ".KKKKK.....",
        ))
        stamp(pixels, metal, ax-3, ay-4, (
            "...KKKKKK...",
            "..KWHHHHMK..",
            ".KHMSSSSSMK.",
            "KWMKDCCDKHMK",
            "KHMKQCQCKMSK",
            "KMSKQCWWKDHK",
            "KMSKKCQKDMSK",
            ".KSMKKKKMSK.",
            "..KDHHMMSK..",
            "...KKKKKK...",
        ))
        stamp(pixels, metal, hx-12, brow-6, (
            "KKK.............",
            "KWHKK...KK......",
            ".KHHMKKKWHKK....",
            "..KMHHWWWWHHKKK.",
            "...KMSDQQSMHHHK.",
            "....KDKCCKDMSK..",
            "......KKKKKKK...",
        ), arc)
    else:
        # A single conductive lance and caged condenser.
        stamp(pixels, metal, x-5, y-3, (
            "......KKK.",
            "....KKWHMK",
            "..KKWHMSDK",
            "KWQQCCKDHK",
            "..KKSSDSMK",
            "....KKMSDK",
            "......KKK.",
        ))
        stamp(pixels, metal, ax-1, ay-4, (
            ".KKKKKKK.",
            "KWHHHHMMK",
            "KMSDKKDMK",
            "KWHKQCKHK",
            "KMMKQCKMK",
            "KMSKCCKSK",
            "KSDKKKDSK",
            "KHHMMMSSK",
            ".KKKKKKK.",
        ))
        stamp(pixels, metal, hx-11, brow-4, (
            "KKK..........",
            "KWHKKKKKKKK..",
            ".KWHHHHHHHMKK",
            "..KSSCQMMMSSK",
            "...KKKKKKKKK.",
        ), arc)


def dragonfly(pixels, metal, gold):
    # Follow the last tail link separately from the rivet in the chimney.
    x, y = min(pt for pt, v in pixels.items() if v == "402339")
    bx, by = max(pt for pt, v in pixels.items() if v == "789bbc")
    steam = ("e0fff2", "b5e4ed")
    if gold:
        # Swept tail fins, ruby thruster and a double pressure casing.
        stamp(pixels, metal, x-13, y-10, (
            "..KKKK...........",
            "..KWHMKK.........",
            "...KWHHMKK.......",
            "....KMHHHMKK.....",
            ".....KSMHHHMK....",
            "......KDMSMMSK...",
            "....KKKKKKKDDKK..",
            "...KWHHHHMMKKHHK.",
            "..KWHMDDDDMSKMMK.",
            ".KKMSKRWWRKSMSDK.",
            "KRQRKRRRRAKMSDDK.",
            ".KKMSKRAAAKSDSDK.",
            "..KSMKDDDKMSKSSK.",
            "...KMMMMSSSKKMDK.",
            "....KKKKKKKDDKK..",
            "......KSMMSMK....",
            ".....KMMSSKK.....",
            "....KHSSKK.......",
            "...KMSKK.........",
            "...KKK...........",
        ))
        stamp(pixels, metal, bx-9, by-5, (
            ".KKKKKKKKKKKKK.",
            "KWWWHHHHHHHMMMK",
            "KMSMSMSSMSMSMDK",
            ".KDDKDKKDKDDKK.",
            "..KHHHKHHHMSK..",
            "..KSMDSMSMDK...",
            "..KDKRKKRKDK...",
            "..KDKAKKAKDK...",
            ".KHHHMMMHHMMK..",
            "KMSDMSMSDSMSDK.",
            ".KKKKKKKKKKKK..",
        ), steam)
    else:
        # Single nozzle with a shallow vertical rudder.
        stamp(pixels, metal, x-11, y-7, (
            "..KKKK.......",
            "...KWHKK.....",
            "....KWHMKK...",
            ".....KMMMSK..",
            "..KKKKKKKDKK.",
            ".KWHHHHMKWHMK",
            "KMKRRRRKMSMSK",
            "KRQRWRAKSMMSK",
            "KSKAAAKKMSDSK",
            ".KMMMSSSKMSDK",
            "..KKKKKKKDKK.",
            ".....KMSSK...",
            "....KMSKK....",
            "...KSKK......",
            "..KK.........",
        ))
        stamp(pixels, metal, bx-7, by-4, (
            ".KKKKKKKKK.",
            "KWHHHHHHMMK",
            "KMMMSMSMSDK",
            ".KDKKKKKDK.",
            "..KMKRAKK..",
            "..KHKRAKK..",
            "..KMSMSDK..",
            ".KWHHHMMSK.",
            "..KKKKKKK..",
        ), steam)

def brummfels(pixels, metal, gold, clip, frame):
    # The amber bolt on the stack travels with the chassis even when the head
    # dips. Read the soles before painting the armour, one per visible foot.
    x, y = next((x, y) for (x, y), v in pixels.items() if v == "e68932"
                and pixels.get((x+1, y)) == "e88742" and pixels.get((x-1, y)) == "ffc751")
    soles = [(i, j) for (i, j), v in pixels.items() if v == "754041"
             and pixels.get((i+1, j)) == "754041" and pixels.get((i-1, j)) == "e88742"
             and pixels.get((i+2, j)) == "e88742"]
    # The dust hides the sole rivets on impact. The near fist crosses the
    # lifted boot in the second half of a stride.
    if clip == 5 and 24 <= frame <= 35:
        soles = [(-12, -2), (8, -2)]
    elif clip == 6:
        soles.extend({
            0: [(-7, -2), (5, -2)], 1: [(4, -2)], 2: [(4, -2)], 5: [(3, -4)],
            16: [(13, -2)], 22: [(-16, -6)], 23: [(-15, -7)], 24: [(-13, -8)],
        }.get(frame, ()))
    fists = [(i, j) for (i, j), v in pixels.items() if j > -21 and v == "ffc751"
             and all(pixels.get((i+k, j)) == "e88742" for k in (-3, -2, -1, 1, 2, 3))]
    spray = ("a4f6fd", "90e9ed", "268e95", "e4b475", "e3dfbf", "b5d8e6", "ffed93", "fff9df")
    if gold:
        # A second tall air intake with a ribbed manifold.
        stamp(pixels, metal, x-14, y-15, (
            "..KKKKKKKKK....",
            ".KWWWHHHHMMK...",
            ".KHHMMMMMMSK...",
            ".KKSDSSSDSKK...",
            "..KMKKDKKSK....",
            "..KHKAKRKSK....",
            "..KHKAKRKSK....",
            "..KMKAKRKSK....",
            "..KMKKKKKSK....",
            ".KWHHHHHHMMK...",
            ".KMMSMMSSSDK...",
            "..KKKDKKDKK....",
            "...KHDSSDK.....",
            "...KMDMSDKKKKK.",
            "...KMDMSDKHHHMK",
            "..KWHHHHMMMSSDK",
            "..KMSSSSSSDDKK.",
            "...KKKDDDKKK...",
            ".....KMMK......",
            ".....KMSK......",
            ".....KMSK......",
            ".....KDSK......",
            ".....KDDK......",
        ), spray)
        stamp(pixels, metal, x-5, y-9, (
            "..KKKKKKKKKK.",
            ".KWHHHHHHMMMK",
            "..KMSMSMSMSK.",
            "...KHKDSDSK..",
            "...KHKDMDKK..",
            "...KHKDSDSK..",
            "...KMKDSDSK..",
            "..KKKKKKKKKK.",
            ".KWWHHHHHHHMK",
            ".KMSMSSSMSMDK",
            "..KKKKKKKKKK.",
        ), spray)
        stamp(pixels, metal, x-15, y+1, (
            ".KKKK....................",
            ".KWHMKKK.................",
            "..KHWHHMMKK....KKKKKK....",
            "...KMHHHHHMKKKKWHHHHMK...",
            "....KMSSMMMSKKMMSSSSMMKK.",
            ".....KKDSSSKKKKKKKKKKDSK.",
            ".......KKKKWWWWHHHHHHMK..",
            "......KKWHHHMMMMMMMMMSK..",
            ".....KWHHMMMSDDDDDDDSSK..",
            "....KWHMMSDKKMMKKKKKDSK..",
            "...KWHMSDKKMMKDDQQQKKSK..",
            "..KWHMSKKMHDKKDCCWWCKDK..",
            ".KWHMSKMMKDSSKDQQQQDKSK..",
            ".KHMSKMDSSHHMKDDDDDKSSK..",
            "KMMSKKMWWMMSSKKHHHMSDK...",
            "KMSKKMMMSSSK...KKKKKK....",
            "KDK.MSSKKK...............",
            "KK..KKK..................",
        ), spray)
        stamp(pixels, metal, x+29, y+2, (
            "...........KKKK.",
            "........KKKMMHK.",
            "..KKKKKKMHHHHK..",
            ".KMHHHHMMSSMK...",
            ".KSMMMSDDDKK....",
            "KKKKKKKKKK......",
            "KHHHHHHMMMK.....",
            "KMMMSSSSSMMK....",
            "KDSDKKDDKSMMK...",
            "KKQCQCKMSKSMMK..",
            "KKCCCQKDMSKSMMK.",
            "DKDDDDKMMMSKSMSK",
            ".KMMMSKKMSSKKDSK",
            "..KKKK..KKKK.KKK",
        ), spray)
    else:
        # Low induction scoop and twin steel guards.
        stamp(pixels, metal, x-12, y-6, (
            ".KKKKKKK....",
            "KWHHHMMMKK..",
            "KMSMMSSSMK..",
            ".KDDKDDDSK..",
            ".KMQKQQKSK..",
            ".KMQKQQKSK..",
            ".KDDKDDDSKKK",
            ".KWHHHHHMMMK",
            ".KMMSSSSSSDK",
            ".KKKDKKKKKKK",
            "..KMSK......",
            "..KMSK......",
            "..KDDK......",
        ), spray)
        stamp(pixels, metal, x-4, y-9, (
            ".KKKKKKKKKK",
            "KWHHHHHHMMK",
            ".KMSSSMSDK.",
            "..KMK..SK..",
            "..KMK..SK..",
            "..KMK..SK..",
            "..KSK..SK..",
            ".KKKKKKKKKK",
            "KWHHHHHHMMK",
            "KMSMSSSSSDK",
            ".KKKKKKKKK.",
        ), spray)
        stamp(pixels, metal, x-13, y+5, (
            "........KKKKKKKKKK...",
            "......KKWHHHHHHHMMKK.",
            "....KKWHHMMMMSMMSSMK.",
            "...KWHHMMSSSSDDDDSSK.",
            "..KWHMMSSKKKKKKKKKDK.",
            ".KWHMSKKKSMSSKQCKKSK.",
            ".KHMSKKMHDSSSKCQKKSK.",
            "KHMKKMMSK...KKKKKSK..",
            "KMKKMSSK.....KMMSSK..",
            "KKKMDKK.......KKKK...",
            "..KKK................",
        ), spray)
        stamp(pixels, metal, x+29, y+6, (
            ".KKKKKKK.....",
            "KWHHHHMMKK...",
            "KMMMSSSSMMK..",
            "KDDDKKKKSMMK.",
            "KQCKKSSSKSMK.",
            "KCQKKMSDKKSK.",
            "KKKK.KSK..KK.",
            ".KK...K......",
        ), spray)

    boots = {}
    for i, j in sorted(soles, reverse=True):
        if gold:
            stamp(boots, metal, i-6, j-5, (
                "...KKKKKKKKKKK...",
                ".KKWHHHHHHHMMSK..",
                "KWHHMKKKKKKMMMMK.",
                "KMMSKRAARAKSMSSK.",
                "KSDKKKKKKKKKDSDK.",
            ))
        else:
            stamp(boots, metal, i-5, j-3, (
                ".KKKKKKKKKKKKK.",
                "KWWHHHMHHHMMSMK",
                "KMSSDSMMSSDSSSK",
            ))
    for (i, j), color in boots.items():
        if pixels.get((i, j)) in (*spray, "e88742", "997343"):
            continue
        if not any(abs(i-fx) <= 8 and fy <= j <= fy+8 for fx, fy in fists):
            pixels[i, j] = color


def dress(role, pixels, level, direction, sheet, clip, frame):
    if level == 1:
        return
    gold = level == 3
    metal = (GOLD if gold else SILVER).copy()
    phase = (frame // 2) % 4
    metal.update(Q="5cd4eb", C="e0fff2" if phase in (1, 2) else "278dcc",
                 R="ff6838" if phase in (1, 2) else "ec3844", A="971b40")
    if role == "brummfels":
        brummfels(pixels, metal, gold, clip, frame)
    else:
        {"bee": bee, "dragonfly": dragonfly}[role](pixels, metal, gold)
