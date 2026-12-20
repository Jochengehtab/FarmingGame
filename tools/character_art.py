"""Hand-plotted flower folk for FarmingGame's original 32-pixel style.

Five original directional designs use bold pixel clusters and vivid blossoms.
The hero and dark hero share a silhouette. All cracks are separately drawn
on the dark hero's overlay so the renderer can make them appear intermittently.
"""
from dataclasses import dataclass
from pathlib import Path

from PIL import Image

PALETTE = {
    "_": "#00000000", "ink": "#17171b", "deep": "#26262c", "shadow": "#45454b",
    "skin0": "#90a9ac", "skin": "#e0e9e9", "skin2": "#ffffff",
    "leather0": "#60331f", "leather": "#b46c3e", "leather2": "#f2bb79",
    "pot0": "#75452c", "pot": "#c98b50", "pot2": "#f7ca89", "pot3": "#ffe0ad",
    "gold0": "#9b551b", "gold": "#efb72b", "gold2": "#fff18b",
    "iron0": "#343b52", "iron": "#778d9e", "iron2": "#cde4e4", "shine": "#fffde8",
    "bone0": "#89969e", "bone": "#e0e9e9", "bone2": "#ffffff",
    "green0": "#175323", "green": "#329b32", "green2": "#83d347", "leafLight": "#c8f76a",
    "pink0": "#922857", "pink": "#e94489", "pink2": "#ff9fc6", "pink3": "#ffd6e5",
    "red0": "#871f36", "red": "#e64a38", "red2": "#ffb040", "red3": "#fff097",
    "blue0": "#28437d", "blue": "#427fce", "blue2": "#8ad6ee", "blue3": "#d2f3ff",
    "violet0": "#614087", "violet": "#a76cd8", "violet2": "#e0b0ff", "violet3": "#f6ddff",
    "yellow0": "#987023", "yellow": "#e7b937", "yellow2": "#fff075", "yellow3": "#fffad1",
    "thorn0": "#482145", "thorn": "#962f61", "thorn2": "#e16091", "thorn3": "#ffafbc",
    "night0": "#2d2850", "night": "#55477c", "night2": "#9393ca", "night3": "#c1bcef",
    "moss0": "#3e5324", "moss": "#7b9637", "moss2": "#b2c95a", "moss3": "#e4f29a",
    "slate0": "#343046", "slate": "#67617d", "slate2": "#aca3b6",
    "crack": "#08070d", "crackEdge": "#652257", "ember": "#ff763e", "mana": "#a8ffe1",
    # The two heroes retain the softer pink, vivid leaf and clay ramps of
    # the user's 32-pixel reference.
    "heroRose0": "#9f2d57", "heroRose": "#c23468", "heroRose2": "#ee7eaa",
    "heroRose3": "#f992b8", "heroRose4": "#fdd5e5",
    "heroLeaf0": "#0d511c", "heroLeaf1": "#136a25", "heroLeaf2": "#228632",
    "heroLeaf3": "#45a83c", "heroLeaf4": "#68c74d",
    "heroWhite": "#fefefe", "heroIce": "#c8d7d9", "heroClay0": "#3f2313",
    "heroClay1": "#8e4e2d", "heroClay2": "#ae6840", "heroClay3": "#d38d59",
    "heroClay4": "#e6aa71", "heroStem0": "#0d0d0d", "heroStem1": "#272727",
    "heroStem2": "#515151", "heroRage": "#e52027",
}

# The owner confirmed that this is their original artwork. Preserve every
# opaque source pixel in the side idle pose and reuse its body for movement.
with Image.open(Path(__file__).resolve().parents[1] / "assets" / "character1_idle.png") as reference:
    REFERENCE_PIXELS = list(reference.convert("RGBA").getdata())
for red, green, blue, alpha in REFERENCE_PIXELS:
    if alpha:
        key = f"ref_{red:02x}{green:02x}{blue:02x}"
        PALETTE[key] = f"#{red:02x}{green:02x}{blue:02x}"


@dataclass(frozen=True)
class Design:
    name: str
    color: str
    trim: str
    hat: str
    weapon: str
    spin: bool = False
    evil: bool = False


DESIGNS = (
    Design("hero", "pink", "pot2", "blossom", "fieldblade", spin=True),
    Design("worker", "yellow", "gold2", "sprout", "pick"),
    Design("blade", "red", "red2", "sunpetal", "sword", spin=True),
    Design("shield", "blue", "blue2", "bell", "axe", spin=True),
    Design("spark", "violet", "violet2", "star", "lantern", spin=True),
    Design("guard", "thorn", "thorn2", "thorn", "spear", evil=True),
    Design("archer", "night", "night2", "cowl", "bow", evil=True),
    Design("enemy_worker", "moss", "moss2", "fungus", "rake", evil=True),
    Design("marshal", "pink", "pot2", "blossom", "fieldblade", evil=True),
)
DIRECTIONS = ("front", "front_left", "left", "back_left", "back")


def poly(color, *points):
    return {"op": "polygon", "color": color, "points": points}


def line(color, *points):
    return {"op": "line", "color": color, "points": points}


def pixel(color, x, y):
    return {"op": "pixel", "color": color, "at": (x, y)}


def rect(color, x1, y1, x2, y2):
    return {"op": "rect", "color": color, "points": [(x1, y1), (x2, y2)]}


def transform(operations, dx=0, dy=0, mirror=False):
    def point(p):
        x, y = p
        return [31-x+dx if mirror else x+dx, y+dy]
    result = []
    for op in operations:
        item = dict(op)
        if item["op"] == "raster":
            x,y = item["at"]
            rows = item["rows"]
            item["at"] = [32-x-len(rows[0])+dx if mirror else x+dx,y+dy]
            if mirror:
                item["rows"] = [row[::-1] for row in rows]
        elif "points" in item:
            item["points"] = [point(p) for p in item["points"]]
            if item["op"] == "rect":
                a, b = item["points"]
                item["points"] = [[min(a[0], b[0]), min(a[1], b[1])], [max(a[0], b[0]), max(a[1], b[1])]]
        else:
            item["at"] = point(item["at"])
        result.append(item)
    return result


# Explicit walking contact, down, passing, contact, down, passing poses.
# Each pair contains the left/far knee and boot, then the right/near leg.
WALK = (
    (((12,23,11,26),(19,23,20,25),0), ((12,24,12,26),(19,24,19,25),1),
     ((13,23,13,25),(18,23,18,26),-1), ((12,23,11,25),(19,23,20,26),0),
     ((12,24,12,25),(19,24,19,26),1), ((13,23,13,26),(18,23,18,25),-1)),
    (((11,23,8,26),(19,23,21,24),0), ((12,24,10,26),(18,23,20,25),1),
     ((14,23,15,24),(17,23,16,26),-1), ((17,23,20,24),(12,23,9,26),0),
     ((17,23,19,25),(13,24,11,26),1), ((15,23,14,26),(17,23,17,24),-1)),
    (((12,23,7,26),(19,23,23,25),0), ((12,24,9,26),(19,23,21,24),1),
     ((15,23,16,24),(16,23,15,26),-1), ((19,23,23,25),(12,23,7,26),0),
     ((19,23,21,24),(12,24,9,26),1), ((16,23,15,26),(15,23,16,24),-1)),
    (((19,23,21,25),(12,23,9,26),0), ((18,24,20,25),(12,23,11,26),1),
     ((17,23,17,26),(14,23,13,24),-1), ((12,23,9,26),(19,23,21,25),0),
     ((12,24,11,26),(18,23,20,25),1), ((14,23,13,24),(17,23,17,26),-1)),
    (((12,23,12,25),(19,23,20,26),0), ((12,24,12,25),(19,24,19,26),1),
     ((13,23,13,26),(18,23,18,25),-1), ((12,23,11,26),(19,23,20,25),0),
     ((12,24,12,26),(19,24,19,25),1), ((13,23,13,25),(18,23,18,26),-1)),
)

# Near hand and far hand in the same six walk phases. Near arm carries equipment.
SWING = (
    (((10,20),(22,18)),((10,20),(22,19)),((11,19),(21,20)),((10,18),(22,21)),((10,19),(22,21)),((11,20),(21,19))),
    (((10,17),(22,21)),((10,18),(21,20)),((12,19),(20,19)),((13,21),(16,16)),((12,20),(17,17)),((11,19),(20,19))),
    (((10,16),(22,21)),((10,18),(21,20)),((13,19),(18,19)),((20,20),(9,17)),((20,19),(11,18)),((15,18),(17,20))),
    (((20,18),(10,21)),((20,19),(11,20)),((18,20),(13,19)),((11,21),(19,17)),((11,20),(18,18)),((15,19),(15,19))),
    (((10,18),(22,21)),((10,19),(22,20)),((11,20),(21,19)),((10,21),(22,18)),((10,20),(22,19)),((11,19),(21,20))),
)


def blade(hand, tip, heavy=False, field=False):
    hx, hy = hand
    tx, ty = tip
    sx = (tx > hx) - (tx < hx)
    sy = (ty > hy) - (ty < hy)
    px, py = -sy, sx
    bx, by = hx+2*sx, hy+2*sy
    width=2 if heavy else 1
    middle=((hx+tx)//2,(hy+ty)//2)
    mx,my=middle
    return [line("ink", (hx-sx,hy-sy),(hx+2*sx,hy+2*sy)),
            poly("ink", (bx+px*(width+1),by+py*(width+1)), (mx+px*(width+1),my+py*(width+1)),
                 (tx,ty), (mx-px*width,my-py*width),(bx-px*(width+1),by-py*(width+1))),
            poly("iron", (bx+px*width,by+py*width),(mx+px*width,my+py*width),(tx-sx,ty-sy),
                 (mx-px*(width-1),my-py*(width-1)),(bx-px*width,by-py*width)),
            line("iron2", (bx,by),(mx,my),(tx-sx,ty-sy)),
            line("gold0" if field else "gold", (bx-2*px,by-2*py),(bx+2*px,by+2*py)), pixel("leather2",hx,hy)]


def equipment(design, hand, tip, attacking=False):
    hx,hy=hand
    tx,ty=tip
    dx=(tx>hx)-(tx<hx); dy=(ty>hy)-(ty<hy)
    px,py=-dy,dx
    kind=design.weapon
    if kind in ("fieldblade","sword","greatblade"):
        return blade(hand,tip,heavy=kind=="greatblade",field=kind=="fieldblade")
    if kind == "bow":
        # The bow remains vertical while the arrow's direction follows the hand pose.
        side = -1 if dx<0 else 1
        cx,cy=hx+side*2,hy-2
        d=[line("ink",(cx-side,cy-7),(cx+side*3,cy-4),(cx+side*4,cy),(cx+side*3,cy+4),(cx-side,cy+7)),
           line("leather2",(cx-side,cy-6),(cx+side*2,cy-4),(cx+side*3,cy),(cx+side*2,cy+4),(cx-side,cy+6)),
           line("bone0",(cx-side,cy-6),(cx-side*(4 if attacking else 1),cy),(cx-side,cy+6)),pixel("gold",cx+side*3,cy)]
        if attacking:
            d += [line("bone2", (cx-side*4,cy),(tx,ty)),pixel("iron2",tx,ty)]
        return d
    # Long tools use a hand-plotted staff and distinctive heads.
    d=[line("ink",(hx-dx*2,hy-dy*2),(tx,ty)),line("leather2",(hx,hy),(tx-dx,ty-dy))]
    if kind == "pick":
        d += [line("ink", (tx-px*4,ty-py*4),(tx-dx,ty-dy),(tx+px*4,ty+py*4)),
              line("iron2", (tx-px*3,ty-py*3),(tx,ty),(tx+px*2,ty+py*2)),pixel("iron",tx+px*3,ty+py*3)]
    elif kind == "rake":
        d += [line("ink",(tx-px*3,ty-py*3),(tx+px*3,ty+py*3)),
              line("iron",(tx-px*3,ty-py*3),(tx+px*3,ty+py*3)),
              *[line("bone0",(tx+px*i,ty+py*i),(tx+px*i+dx*2,ty+py*i+dy*2)) for i in (-2,0,2)]]
    elif kind == "axe":
        d += [poly("ink", (tx-2*px,ty-2*py),(tx-2*dx-4*px,ty-2*dy-4*py),
                   (tx+2*dx-4*px,ty+2*dy-4*py),(tx+3*dx,ty+3*dy),(tx+px,ty+py)),
              line("iron2", (tx-2*px,ty-2*py),(tx-3*px,ty-3*py),(tx+dx-3*px,ty+dy-3*py))]
    elif kind == "spear":
        d += [poly("ink",(tx-dx*3-px*2,ty-dy*3-py*2),(tx+dx*3,ty+dy*3),(tx-dx*3+px*2,ty-dy*3+py*2)),
              line("iron2",(tx-dx*2,ty-dy*2),(tx+dx*2,ty+dy*2))]
    elif kind == "lantern":
        d += [poly("ink",(tx-3,ty-3),(tx,ty-5),(tx+3,ty-3),(tx+3,ty+2),(tx,ty+4),(tx-3,ty+2)),
              poly("gold0",(tx-2,ty-2),(tx,ty-3),(tx+2,ty-2),(tx+2,ty+1),(tx,ty+2),(tx-2,ty+1)),
              rect("mana",tx-1,ty-2,tx+1,ty+1),pixel("shine",tx-1,ty-2),line("gold2",(tx-2,ty+2),(tx+2,ty+2))]
    return d


def shield(x,y):
    return [poly("ink",(x-4,y-5),(x+2,y-6),(x+5,y-3),(x+5,y+3),(x+1,y+6),(x-3,y+4),(x-5,y)),
            poly("gold0",(x-3,y-4),(x+2,y-5),(x+4,y-2),(x+4,y+2),(x+1,y+5),(x-2,y+3),(x-4,y)),
            poly("leather0",(x-2,y-3),(x+2,y-4),(x+3,y-1),(x+3,y+2),(x,y+3),(x-3,y+1)),
            line("leather2",(x-2,y-2),(x-2,y+1)), line("gold",(x-3,y-4),(x+1,y-5),(x+3,y-3)),
            poly("iron0",(x,y-2),(x+2,y),(x,y+2),(x-2,y)), pixel("iron2",x-1,y-1),pixel("gold2",x,y-2)]


# Six attack poses: wind-up, anticipation, release, extension, recoil, guard.
# Each entry has near hand, weapon tip and body height offset. The direction
# tables describe the actual motion of the hands and weapon, including overhead
# attacks and rear-facing arcs. All points stay on the native pixel grid.
ATTACK = (
    (((22,15),(26,4),0),((21,12),(17,-3),-1),((19,15),(6,2),0),((18,21),(6,26),1),((22,20),(31,20),0),((22,18),(28,12),0)),
    (((20,14),(29,5),0),((21,11),(22,-4),-1),((16,14),(1,4),0),((10,20),(-4,23),1),((15,20),(2,19),0),((20,19),(9,13),0)),
    (((21,14),(30,6),0),((20,11),(24,-4),-1),((13,14),(-1,4),0),((8,19),(-6,18),1),((12,21),(0,22),0),((19,19),(6,14),0)),
    (((21,15),(29,5),0),((20,11),(21,-4),-1),((14,12),(-2,1),0),((8,15),(-5,9),1),((12,18),(1,14),0),((19,19),(10,12),0)),
    (((22,15),(29,6),0),((21,11),(22,-4),-1),((16,11),(4,-2),0),((13,14),(2,2),1),((17,17),(7,8),0),((22,18),(27,12),0)),
)


# Hand positions for floating, reach, catch, pull, release, recovery, glide.
SWIM_HANDS = (
    (((8,25),(23,25)),((6,23),(25,18)),((7,27),(26,21)),((11,26),(25,25)),((8,19),(22,27)),((5,21),(23,26)),((7,25),(25,22))),
    (((8,25),(22,25)),((6,19),(24,25)),((4,22),(23,26)),((7,26),(21,24)),((11,27),(16,21)),((14,26),(8,18)),((9,25),(6,22))),
    (((11,25),(21,25)),((8,24),(7,18)),((5,24),(4,22)),((10,26),(8,26)),((20,25),(19,24)),((18,21),(24,22)),((12,25),(9,21))),
    (((10,25),(22,25)),((6,24),(6,18)),((5,20),(9,26)),((10,25),(14,27)),((17,26),(23,24)),((23,20),(24,23)),((11,24),(8,21))),
    (((8,25),(23,25)),((8,23),(24,17)),((6,26),(26,20)),((9,26),(25,25)),((8,18),(22,27)),((5,21),(23,26)),((8,25),(25,22))),
)




def head(design, direction, bob=0):
    """Blossom, ivory face, and emerald leaf collar in five hand-plotted views."""
    c=design.color
    # The left-facing forms expose a cheek on the left. Rear heads keep the
    # crown shape and show leaves around the back of the flower instead.
    cap = (
        ((11,1),(14,-1),(20,-1),(23,1),(25,4),(25,8),(23,10),(10,10),(9,7),(9,4)),
        ((11,1),(14,-1),(20,-1),(23,2),(24,5),(24,9),(20,10),(9,10),(8,7),(9,3)),
        ((11,1),(14,-1),(20,-1),(23,1),(24,4),(24,9),(20,11),(9,10),(8,6),(9,3)),
        ((11,1),(14,-1),(20,-1),(23,2),(24,5),(24,9),(20,11),(9,10),(9,4)),
        ((11,1),(14,-1),(20,-1),(23,1),(25,5),(25,8),(22,11),(10,10),(9,7),(9,4)),
    )
    face=(
        ((11,8),(21,8),(24,10),(23,14),(20,17),(12,17),(9,14),(9,10)),
        ((10,8),(21,9),(23,11),(21,15),(18,17),(11,16),(8,13),(7,11),(9,9)),
        ((10,8),(21,9),(22,12),(21,15),(17,17),(10,16),(7,13),(7,11),(9,9)),
        ((11,8),(21,8),(23,11),(22,15),(18,17),(11,16),(9,13),(9,10)),
        ((11,8),(21,8),(24,10),(23,14),(20,17),(12,17),(9,14),(9,10)),
    )
    d=[poly(c+"0",*cap[direction]),poly(c,(11,4),(13,1),(19,0),(22,2),(24,5),(23,8),(11,8)),
       poly(c+"2",(12,3),(15,1),(19,1),(21,3),(22,5),(20,7),(12,7)),
       line(c+"3",(14,2),(19,2),(21,4)),pixel(c+"3",13,3)]
    if design.hat == "sunpetal":
        d += [poly(c+"0",(8,5),(8,2),(11,3),(12,-2),(15,0),(18,-3),(20,0),(24,-1),(23,3),(27,3),(25,8)),
              poly(c,(10,4),(12,4),(13,0),(16,2),(18,-1),(20,2),(23,1),(22,4),(25,4),(23,7),(11,7)),
              line(c+"2",(12,4),(13,1),(16,3),(18,0),(20,3)),line(c+"3",(14,5),(20,5))]
    elif design.hat == "bell":
        d += [poly(c+"0",(8,8),(11,5),(11,1),(14,-2),(20,-2),(23,1),(23,5),(26,8),(23,10),(10,10)),
              poly(c,(10,8),(12,5),(12,1),(15,-1),(20,-1),(22,2),(22,6),(24,8),(21,9),(12,9)),
              line(c+"2",(13,5),(14,1),(17,0),(20,1)),line(c+"3",(15,1),(18,0)),line(c+"2",(12,8),(22,8))]
    elif design.hat == "star":
        d += [poly(c+"0",(8,5),(12,3),(12,-1),(16,1),(19,-3),(21,1),(25,0),(24,4),(27,7),(22,9),(10,9)),
              poly(c,(10,5),(13,4),(13,1),(16,3),(19,-1),(20,3),(23,2),(22,5),(25,7),(20,8),(11,8)),
              line(c+"2",(13,4),(16,3),(19,0),(20,3),(22,3)),pixel(c+"3",19,2)]
    elif design.hat in ("sprout","fungus"):
        d += [poly(c+"0",(8,7),(10,3),(14,0),(20,0),(24,3),(26,7),(24,9),(9,9)),
              poly(c,(10,6),(12,3),(15,1),(20,1),(23,4),(24,7),(11,8)),
              line(c+"2",(12,4),(15,2),(19,2),(22,4)),pixel(c+"3",16,2)]
        if design.hat=="sprout":
            d += [poly("green0",(16,1),(14,-2),(10,-3),(10,-1),(14,2),(18,2),(22,-2),(22,-3),(18,-2)),
                  line("green2",(11,-2),(15,0),(18,0),(21,-2))]
        else:
            d += [rect(c+"3",12,4,14,5),rect(c+"2",20,3,21,4),pixel("deep",23,6)]
    elif design.hat in ("thorn","cowl"):
        d += [poly(c+"0",(7,8),(8,1),(12,3),(13,-3),(17,0),(21,-2),(23,3),(26,1),(25,9),(9,10)),
              poly(c,(9,7),(10,3),(13,5),(14,0),(17,2),(20,0),(22,5),(24,3),(23,8),(11,9)),
              line(c+"2",(11,6),(14,1),(17,3),(20,1),(22,5)),pixel(c+"3",14,1)]
    # The ivory head is framed by two overlapping leaves, like the source's
    # contrasting flower, pale face and green collar color blocks.
    d += [poly("green0",*face[direction])]
    if direction==0:
        d += [poly("skin0",(11,10),(21,10),(22,12),(20,15),(18,16),(13,16),(10,13),(10,11)),
              poly("skin2",(12,10),(20,10),(21,12),(19,15),(13,15),(11,13)),
              pixel("deep",13,12),pixel("deep",19,12),pixel("skin0",16,14)]
    elif direction in (1,2):
        d += [poly("skin0",(11,10),(20,10),(21,13),(18,16),(12,15),(9,13),(9,11)),
              poly("skin2",(11,10),(19,10),(20,12),(17,15),(12,15),(9,12)),pixel("deep",12,12)]
        if direction==1: d += [pixel("deep",17,12)]
    else:
        d += [poly("skin0",(11,10),(21,10),(22,13),(19,16),(12,16),(10,13)),
              poly("skin",(12,10),(20,10),(21,12),(18,15),(13,15),(11,12)),
              line("skin2",(12,11),(16,10),(19,11))]
    leaves = (
        ((7,8),(11,8),(13,9),(20,9),(22,8),(26,9),(25,12),(21,13),(18,11),(13,11),(10,12),(7,11)),
        ((6,9),(11,8),(14,9),(21,9),(24,8),(25,10),(22,12),(17,11),(11,11),(8,12),(6,11)),
        ((6,9),(10,8),(13,9),(19,9),(23,8),(25,9),(24,11),(20,12),(15,11),(10,11),(7,12)),
        ((8,8),(12,9),(17,9),(21,8),(25,9),(25,12),(20,13),(16,12),(12,13),(8,11)),
        ((7,8),(11,8),(15,10),(21,8),(26,9),(25,12),(20,13),(16,12),(12,13),(8,11)),
    )
    d += [poly("green0",*leaves[direction]), line("green",(8,9),(12,9),(15,10),(20,10),(24,9)),
          line("green2",(9,9),(12,9),(14,10)),pixel("leafLight",10,9),line("green2",(21,10),(24,9))]
    if design.evil and direction<3:
        # A tiny ember-colored eye is visible even between the crack pulses.
        d += [pixel("crack",12,13),pixel("ember",13,13)]
        if direction==0: d += [pixel("crack",19,13)]
    return transform(d,dy=bob)


def body(design,direction,bob=0):
    """Terracotta planter body, with strong warm pixel clusters."""
    c0,c,c2=("pot0","pot","pot2") if design.name in ("hero","marshal","worker","blade") else ("slate0","slate","slate2")
    outer=(
        ((10,15),(21,15),(23,17),(22,22),(19,24),(12,24),(9,22),(8,18)),
        ((10,15),(21,15),(22,17),(21,22),(18,24),(11,23),(8,21),(8,17)),
        ((11,15),(21,15),(23,17),(21,22),(18,24),(11,23),(9,21),(9,17)),
        ((10,15),(21,15),(23,17),(22,22),(19,24),(12,24),(9,22),(8,18)),
        ((10,15),(21,15),(23,17),(22,22),(19,24),(12,24),(9,22),(8,18)),
    )
    d=[poly("ink",*outer[direction]),poly(c0,(10,16),(20,16),(22,18),(20,22),(18,23),(12,23),(10,21),(9,18)),
       poly(c,(11,17),(20,17),(21,19),(19,22),(12,22),(10,20)),
       poly(c2,(11,18),(16,17),(20,18),(19,20),(14,22),(11,20)),
       line("pot3" if c=="pot" else "shine",(12,18),(16,18),(18,19)),
       line(c0,(10,16),(20,16)),line(c,(11,16),(19,16))]
    if design.name not in ("hero","marshal"):
        d += [line(design.trim,(11,21),(14,22),(20,21)),pixel(design.trim,15,20)]
    if direction>=3:
        d += [line(c0,(15,18),(15,22)),pixel(c2,16,19)]
    return transform(d,dy=bob)


def leg(pose,hip,bob,far,direction):
    kx,ky,bx,by=pose
    side=-1 if direction in (1,2,3) else 1
    return [poly("ink",(hip-1,21+bob),(hip+1,21+bob),(kx+1,ky),(bx+1,by-1),(bx+2*side,by),
                 (bx+side,by+1),(bx-2,by+1),(bx-2,by),(kx-1,ky),(hip-2,23+bob)),
            line("deep" if far else "shadow",(hip,22+bob),(kx,ky),(bx,by-1)),
            line("deep",(bx-1,by),(bx+side,by)),pixel("shadow",bx,by)]


def arm(shoulder,hand,far=False):
    sx,sy=shoulder; hx,hy=hand
    elbow=((sx+hx)//2,(sy+hy)//2+1)
    return [line("ink",(sx-1,sy),(elbow[0]-1,elbow[1]),(hx-1,hy)),
            line("ink",(sx,sy),elbow,(hx,hy)),line("shadow" if not far else "deep",(sx,sy-1),elbow,(hx,hy-1)),
            line("ink",(hx-1,hy),(hx+1,hy)),pixel("shadow",hx,hy)]


def land_pose(design, direction, clip, phase=0, mirror=False):
    if design.name in ("hero", "marshal"):
        return original_hero_land(design,direction,clip,phase,mirror)
    if clip=="walk":
        farleg,nearleg,bob=WALK[direction][phase]
        farhand,nearhand=SWING[direction][phase]
    elif clip=="attack":
        nearhand,tip,bob=ATTACK[direction][phase]
        farleg,nearleg,_=WALK[direction][(phase+2)%6]
        farhand=(10,21) if direction!=2 else (18,21)
    else:
        farleg,nearleg,bob=(12,23,12,26),(19,23,19,26),0
        farhand=(8,21); nearhand=(24,21) if direction in (0,4) else (9,21)
    if clip!="attack":
        tip=(nearhand[0]+(8 if direction in (0,4) or nearhand[0]>17 else -8),nearhand[1]-9)
    tip=(tip[0],min(tip[1],20))
    far_shoulder=(10,18+bob); near_shoulder=(21,18+bob) if direction!=2 else (17,18+bob)
    base=[]; front=[]
    held=equipment(design,nearhand,tip,clip=="attack")
    if direction>=3: base+=held
    base+=leg(farleg,14,bob,True,direction)+leg(nearleg,18,bob,False,direction)
    base+=arm(far_shoulder,farhand,True)+body(design,direction,bob)
    if design.name=="shield":
        if direction>=3: front+=shield(15,18+bob)
        else: front+=shield(farhand[0],farhand[1]-3)
    front+=arm(near_shoulder,nearhand)
    if direction<3: front+=held
    front+=[pixel("shadow",nearhand[0],nearhand[1])]
    layers=[("base",base),("head",head(design,direction,bob)),("foreground",front)]
    return [(layer,transform(ops,16,28,mirror)) for layer,ops in layers]


def swim_pose(design,direction,phase):
    if design.name in ("hero", "marshal"):
        return original_hero_swim(design,direction,phase)
    left,right=SWIM_HANDS[direction][phase]
    bob=(0,-1,0,1,0,-1,0)[phase]
    c0,c,c2=("pot0","pot","pot2") if design.name in ("hero","marshal","worker","blade") else ("slate0","slate","slate2")
    base=[poly("ink",(10,21),(21,21),(24,24),(22,27),(9,27),(7,24)),
          poly(c0,(10,22),(21,22),(23,24),(21,26),(10,26),(8,24)),
          poly(c,(11,22),(20,22),(21,24),(18,25),(11,25),(10,24)),
          line(c2,(11,23),(16,22),(20,23))]
    base+=arm((10,23),left,True)
    front=arm((21,23),right)
    layers=[("base",base),("head",transform(head(design,direction),dy=8+bob)),("foreground",front)]
    return layers

# The hero pair uses a separate, more faithful set of on-grid silhouettes.
# Coordinates are authored facing right and mirrored for the engine's left rows.
# The pink cap deliberately retains the large white highlight, and the face
# stays a solid ivory shape within the green leaf frame.
def original_hero_head(direction, evil=False, bob=0):
    side = direction in (1, 2, 3)
    rear = direction >= 3
    d = [
        poly("heroRose0", (14,0),(19,0),(22,2),(23,3),(23,8),(21,10),(12,9),(12,5),(13,3)),
        poly("heroRose", (14,1),(19,0),(21,2),(22,4),(22,8),(20,9),(13,8),(13,5)),
        poly("heroRose2", (15,1),(20,1),(21,3),(21,7),(19,8),(14,7),(14,4)),
        poly("heroRose3", (15,2),(20,2),(21,4),(20,7),(15,7),(15,4)),
        line("heroRose4", (15,2),(20,2)),
    ]
    if not rear:
        d += [poly("heroWhite", (16,3),(19,3),(20,4),(20,8),(15,8),(15,5)),
              pixel("heroRose4",15,3)]
    else:
        d += [line("heroRose4",(15,3),(18,3),(20,4)),line("heroRose",(19,5),(21,6),(21,8))]
    cap_end = len(d)
    if side:
        d += [poly("heroLeaf0",(9,6),(13,6),(13,7),(18,7),(18,8),(23,8),(23,9),(26,9),(26,12),(24,12),(24,14),(22,15),(21,17),(12,17),(11,15),(10,15),(10,10),(8,10),(8,8)),
              poly("heroIce",(11,10),(20,10),(20,11),(23,11),(23,13),(21,15),(20,16),(12,16),(10,14),(10,11)),
              poly("heroWhite",(12,10),(19,10),(19,11),(22,11),(22,13),(20,15),(13,16),(12,15),(11,14),(11,11)),
              poly("heroLeaf2",(9,7),(13,7),(14,8),(19,8),(20,9),(24,9),(25,10),(25,11),(23,11),(22,10),(19,10),(18,9),(12,9),(10,10),(10,15),(9,14)),
              line("heroLeaf3",(9,8),(12,8),(15,9),(19,9)),line("heroLeaf4",(10,8),(12,8),(13,9)),
              line("heroLeaf3",(21,10),(24,10)),pixel("heroLeaf4",24,10),
              line("heroLeaf1",(23,12),(23,14),(22,15))]
        if rear:
            d += [poly("heroLeaf1",(10,10),(14,10),(16,11),(21,11),(22,13),(20,16),(12,16),(10,14)),
                  line("heroLeaf2",(12,11),(13,14),(17,15),(20,14)),line("heroLeaf3",(13,11),(16,12),(20,12))]
    else:
        # Front and rear views open the leaf collar across the white oval.
        d += [poly("heroLeaf0",(8,8),(11,6),(14,7),(19,7),(21,6),(24,8),(26,9),(25,12),(23,12),(23,14),(21,17),(12,17),(10,15),(9,12),(7,11),(7,9)),
              poly("heroIce",(11,10),(21,10),(23,12),(22,14),(20,16),(13,16),(10,14),(10,11)),
              poly("heroWhite",(12,10),(20,10),(22,12),(21,14),(19,15),(13,15),(11,14),(11,11)),
              poly("heroLeaf2",(8,9),(11,7),(14,8),(19,8),(21,7),(25,9),(25,10),(23,11),(20,9),(14,9),(11,10),(9,11)),
              line("heroLeaf3",(9,9),(11,8),(14,9)),line("heroLeaf4",(10,8),(12,8)),line("heroLeaf3",(20,9),(23,9),(24,10))]
        if rear:
            d += [poly("heroLeaf1",(10,11),(13,10),(20,10),(23,11),(22,14),(20,16),(13,16),(10,14)),
                  line("heroLeaf2",(12,11),(16,12),(21,11)),line("heroLeaf3",(14,11),(16,12),(18,11))]
    # Keep the leaf band and ivory face high, with the longer bare root
    # legs and broad tan torso visible in the reference.
    d = d[:cap_end] + transform(d[cap_end:],dy=-2)
    if evil and not rear:
        # A tiny red mark in the cap, as in the marked-up reference image.
        d += [line("heroRage",(16,3),(17,3)),pixel("heroRage",17,4)]
    return transform(d,dy=bob,mirror=side)


def original_hero_body(direction,bob=0):
    d=[poly("heroClay0",(10,14),(14,13),(20,14),(22,16),(22,20),(20,22),(11,22),(8,20),(8,17),(9,16)),
       poly("heroClay1",(10,15),(14,14),(20,15),(21,17),(21,20),(19,21),(11,21),(9,19),(9,17)),
       poly("heroClay2",(11,15),(19,15),(20,17),(20,20),(16,21),(11,20),(10,19)),
       poly("heroClay3",(12,16),(18,16),(20,17),(19,19),(16,20),(11,19),(11,17)),
       poly("heroClay4",(12,16),(18,16),(19,17),(19,18),(16,19),(12,18)),
       line("heroClay0",(10,14),(13,14)),line("heroClay2",(10,15),(16,15)),
       line("heroClay1",(10,20),(12,21),(19,21)),pixel("heroClay3",10,18)]
    if direction>=3:
        d += [line("heroClay2",(13,16),(13,19),(15,20)),line("heroClay1",(18,16),(18,19))]
    return transform(d,dy=bob-2,mirror=direction in (1,2,3))


def original_hero_leg(pose,hip,bob,far,direction):
    kx,ky,bx,by=pose
    side=-1 if direction in (1,2,3) else 1
    d=[poly("heroStem0",(hip-2,18+bob),(hip+1,18+bob),(kx+1,ky),(bx+1,by-1),(bx+side*2,by),(bx+side,by+1),(bx-2,by+1),(bx-2,by-1),(kx-1,ky),(hip-2,21+bob)),
       line("heroStem1",(hip,20+bob),(kx,ky),(bx,by-1)),line("heroStem2",(kx,ky),(bx,by-1)),
       line("heroStem1",(bx-1,by),(bx+side,by))]
    return d


def original_hero_arm(shoulder,hand,far=False):
    sx,sy=shoulder; hx,hy=hand
    ex,ey=(sx+hx)//2,(sy+hy)//2+1
    return [poly("heroStem0",(sx-1,sy-1),(sx+1,sy-1),(ex+1,ey-1),(hx+1,hy-1),
                 (hx+1,hy+1),(hx-1,hy+1),(ex-1,ey+1),(sx-1,sy+1)),
            line("heroStem1",(sx,sy),(ex,ey),(hx,hy)),
            line("heroStem2" if not far else "heroStem1",(sx,sy),(ex,ey)),pixel("heroStem1",hx+1,hy)]


def reference_hero_pixels(whole_pose=False, bob=0, evil=False, head_only=False, walk_core=False):
    """Source RGBA, aligned to the native ground line and facing left."""
    rows = []
    for y in range(30 if whole_pose else 16 if head_only else 22 if walk_core else 23):
        row = []
        for x in range(32):
            red, green, blue, alpha = REFERENCE_PIXELS[y*32+x]
            if alpha and (whole_pose or (y <= 22 and (y <= 15 or x <= 20))):
                row.append(f"ref_{red:02x}{green:02x}{blue:02x}")
            else:
                row.append("_")
        rows.append(row)
    drawing = [{"op":"raster","at":(0,-2),"rows":rows}]
    if evil:
        drawing += [line("heroRage",(16,3),(17,3)),pixel("heroRage",17,4)]
    return transform(drawing,dy=bob,mirror=True)


def original_hero_cracks(direction,bob=0,swim=False):
    # Broad, clean fractures following the user's sketch: branching cap
    # fracture and two separate slashes across the warm clay body.
    cap=[line("crack",(21,2),(21,4),(20,5),(20,6),(19,8)),
         line("crack",(21,4),(22,2)),pixel("crack",20,4)]
    clay=[line("crack",(14,16),(13,17),(11,18)),
          line("crack",(20,16),(19,17),(17,19),(16,20))]
    mirror=direction in (1,2,3)
    if swim:
        return transform(cap,dy=8+bob,mirror=mirror)+transform([
            line("crack",(13,23),(11,24)),line("crack",(20,23),(17,25))],mirror=mirror)
    return transform(cap,dy=bob,mirror=mirror)+transform(clay,dy=bob-2,mirror=mirror)


def original_hero_land(design,direction,clip,phase=0,mirror=False):
    if clip=="walk" and not design.evil:
        return hero_walk_pose(direction,phase,mirror)
    side=direction in (1,2,3)
    if clip=="walk":
        farleg,nearleg,bob=WALK[direction][phase]
        farhand,nearhand=SWING[direction][phase]
    elif clip=="attack":
        nearhand,tip,bob=ATTACK[direction][phase]
        farleg,nearleg,_=WALK[direction][(phase+2)%6]
        farhand=(10,20) if not side else (20,19)
        if design.evil:
            # The corrupted hero summons roots with bare hands: gather,
            # raise, reach, release, recoil and lower. No sword is drawn.
            cast = (((12,12),(21,12),0),((9,9),(22,9),-1),
                    ((6,12),(25,12),0),((5,18),(26,18),1),
                    ((8,19),(24,19),0),((10,20),(22,20),0))
            left,right,bob=cast[phase]
            farhand,nearhand=(right,left) if side else (left,right)
            farleg,nearleg=((21,23,22,25),(15,24,14,26)) if side else ((12,23,11,26),(19,23,19,26))
    else:
        # Reference pose: staggered black root legs and a free bent hand.
        bob=0
        farleg,nearleg=((21,23,22,25),(15,24,14,26)) if side else ((12,23,11,26),(19,23,19,26))
        farhand,nearhand=((22,18),(5,19)) if side else ((8,19),(24,19))
    if direction == 2 and clip == "idle":
        layers = [("base", reference_hero_pixels(whole_pose=True, evil=design.evil))]
        if design.evil:
            layers.append(("cracks",original_hero_cracks(direction)))
        return [(layer,transform(ops,16,28,mirror)) for layer,ops in layers]
    base=original_hero_leg(farleg,20 if side else 13,bob,True,direction)+original_hero_leg(nearleg,14 if side else 19,bob,False,direction)
    base+=original_hero_arm((20,15+bob) if side else (10,15+bob),farhand,True)
    if direction not in (1,2):
        base+=original_hero_body(direction,bob)
    foreground=original_hero_arm((11,15+bob) if side else (21,15+bob),nearhand)
    if clip=="attack" and not design.evil:
        # The blade is drawn during attacks, leaving the original unarmed
        # reference silhouette clearly visible when walking or standing.
        foreground+=blade(nearhand,(tip[0],min(tip[1],20)),field=True)
    upper = reference_hero_pixels(bob=bob,evil=design.evil) if direction in (1,2) else original_hero_head(direction,design.evil,bob)
    layers=[("base",base),("head",upper),("foreground",foreground)]
    if design.evil: layers.append(("cracks",original_hero_cracks(direction,bob)))
    return [(layer,transform(ops,16,28,mirror)) for layer,ops in layers]


def original_hero_swim(design,direction,phase):
    left,right=SWIM_HANDS[direction][phase]
    bob=(0,-1,0,1,0,-1,0)[phase]
    base=[poly("heroClay0",(10,21),(21,21),(23,24),(21,27),(10,27),(8,24)),
          poly("heroClay2",(10,22),(21,22),(22,24),(20,26),(10,26),(9,24)),
          poly("heroClay4",(11,22),(20,22),(21,24),(18,25),(11,25),(10,24))]
    base+=original_hero_arm((10,23),left,True)
    foreground=original_hero_arm((21,23),right)
    head = (reference_hero_pixels(evil=design.evil,head_only=True) if direction in (1,2)
            else original_hero_head(direction,design.evil))
    layers=[("base",base),("head",transform(head,dy=8+bob)),("foreground",foreground)]
    if design.evil: layers.append(("cracks",original_hero_cracks(direction,bob,True)))
    return layers

# Six hand-plotted steps of the player: contact, compression, passing,
# contact, compression, passing. A planted boot moves progressively back
# relative to the torso while the other boot is lifted and brought forward.
# Knee and ankle coordinates belong to the same leg throughout the cycle.
HERO_SIDE_FAR = (
    ((20,23),(21,26)), ((20,22),(20,24)), ((15,22),(14,24)),
    ((13,23),(10,27)), ((15,24),(13,27)), ((17,23),(16,27)),
)
HERO_SIDE_NEAR = HERO_SIDE_FAR[3:] + HERO_SIDE_FAR[:3]
HERO_DIAGONAL_FAR = (
    ((19,23),(21,26)), ((19,22),(20,24)), ((16,22),(15,24)),
    ((13,23),(11,27)), ((15,24),(14,27)), ((17,23),(17,27)),
)
HERO_DIAGONAL_NEAR = HERO_DIAGONAL_FAR[3:] + HERO_DIAGONAL_FAR[:3]
# In foreshortened views the feet travel mainly in screen depth instead
# of swinging sideways. One foot stays on the contact line at every step.
HERO_FRONT_FEET = (
    (((13,23),(12,27)),((19,22),(20,25))),
    (((13,24),(12,27)),((20,22),(20,23))),
    (((13,23),(13,26)),((19,24),(19,27))),
    (((12,22),(12,25)),((19,23),(20,27))),
    (((12,22),(12,23)),((19,24),(20,27))),
    (((13,24),(13,27)),((19,23),(19,26))),
)
HERO_BACK_FEET = (
    (((13,22),(12,25)),((19,23),(20,27))),
    (((13,22),(12,23)),((19,24),(20,27))),
    (((13,24),(13,27)),((19,23),(19,26))),
    (((13,23),(12,27)),((19,22),(20,25))),
    (((13,24),(12,27)),((20,22),(20,23))),
    (((13,23),(13,26)),((19,24),(19,27))),
)
# Elbow and hand positions keep each limb at the edge of the body rather
# than dragging a black segment across its face and clay front.
HERO_SIDE_ARMS = (
    (((20,17),(19,18)),((10,17),(12,20))),
    (((21,18),(22,20)),((10,18),(10,21))),
    (((22,18),(24,19)),((9,17),(8,19))),
    (((23,18),(25,19)),((9,17),(7,18))),
    (((22,18),(23,20)),((10,18),(9,20))),
    (((20,18),(20,19)),((11,18),(12,20))),
)
HERO_FRONT_ARMS = (
    (((9,17),(8,19)),((22,18),(22,21))),
    (((9,18),(8,20)),((22,18),(23,20))),
    (((9,19),(9,21)),((22,17),(23,19))),
    (((9,18),(9,21)),((22,17),(23,19))),
    (((9,18),(8,20)),((22,18),(23,20))),
    (((9,17),(8,19)),((22,19),(22,21))),
)


def walking_root(points, far=False):
    """Connected, two-to-three-pixel root limb with a subdued far-side shade."""
    return [line("heroStem0",*((x-1,y) for x,y in points)),
            line("heroStem0",*((x+1,y) for x,y in points)),
            line("heroStem1",*points),
            line("heroStem1" if far else "heroStem2",*((x,y) for x,y in points[:-1]))]


def walking_boot(hip, knee, ankle, far, side):
    x,y=ankle
    d=walking_root((hip,knee,(x,y-1)),far)
    if side:
        d += [poly("heroStem0",(x,y-2),(x+1,y-1),(x+1,y),(x-3,y),(x-3,y-1),(x-1,y-1)),
              line("heroStem1",(x-2,y-1),(x,y-1)),pixel("heroStem1" if far else "heroStem2",x,y-2)]
    else:
        d += [poly("heroStem0",(x-1,y-2),(x+1,y-2),(x+2,y-1),(x+2,y),(x-2,y),(x-2,y-1)),
              line("heroStem1",(x-1,y-1),(x+1,y-1)),pixel("heroStem1" if far else "heroStem2",x,y-2)]
    return d


def hero_walk_pose(direction,phase,mirror=False):
    side=direction in (1,2,3)
    bob=(0,1,0,0,1,0)[phase]
    if side:
        far_steps,near_steps=(HERO_SIDE_FAR,HERO_SIDE_NEAR) if direction==2 else (HERO_DIAGONAL_FAR,HERO_DIAGONAL_NEAR)
        far_knee,far_ankle=far_steps[phase]
        near_knee,near_ankle=near_steps[phase]
        far_hip,near_hip=(19,19+bob),(14,19+bob)
        far_shoulder,near_shoulder=(21,14+bob),(11,14+bob)
        (far_elbow,far_hand),(near_elbow,near_hand)=HERO_SIDE_ARMS[phase]
    else:
        (far_knee,far_ankle),(near_knee,near_ankle)=(HERO_FRONT_FEET if direction==0 else HERO_BACK_FEET)[phase]
        far_hip,near_hip=(13,19+bob),(19,19+bob)
        far_shoulder,near_shoulder=(10,14+bob),(21,14+bob)
        (far_elbow,far_hand),(near_elbow,near_hand)=HERO_FRONT_ARMS[(phase+3)%6 if direction==4 else phase]
    far_elbow=(far_elbow[0],far_elbow[1]+bob)
    far_hand=(far_hand[0],far_hand[1]+bob)
    near_elbow=(near_elbow[0],near_elbow[1]+bob)
    near_hand=(near_hand[0],near_hand[1]+bob)
    d=walking_boot(far_hip,far_knee,far_ankle,True,side)
    d+=walking_boot(near_hip,near_knee,near_ankle,False,side)
    d+=walking_root((far_shoulder,far_elbow,far_hand),True)
    if direction in (1,2):
        head=reference_hero_pixels(bob=bob,walk_core=True)
    else:
        d+=original_hero_body(direction,bob)
        head=original_hero_head(direction,bob=bob)
    front=walking_root((near_shoulder,near_elbow,near_hand))
    front+= [line("heroStem0",(near_hand[0]-1,near_hand[1]),(near_hand[0]+1,near_hand[1])),
             pixel("heroStem2",*near_hand)]
    return [(layer,transform(ops,16,28,mirror)) for layer,ops in (("base",d),("head",head),("foreground",front))]
