"""Original 32-pixel fantasy units and hand-blocked directional poses for pixelart MCP."""
from dataclasses import dataclass

# Each design uses the same material roles, with a different tailored palette.
COMMON = {
    "I": "20202B", "D": "161821", "W": "8E9BAA", "X": "E3E7E4",
    "Y": "765039", "Z": "B88B57", "B": "493B36", "K": "342A31",
    "N": "645459", "F": "D3AA83", "G": "9E705B", "E": "F7D8AA",
    "A": "F7E5AC", "R": "B44742",
}


@dataclass(frozen=True)
class Unit:
    name: str
    palette: dict
    head: str
    gear: str
    spin: bool = False


def unit(name, head, gear, shades, spin=False, face=None):
    palette = dict(COMMON, **dict(zip("SMHLTUC", shades)))
    if face:
        palette.update(dict(zip("FGE", face)))
    return Unit(name, palette, head, gear, spin)


UNITS = (
    unit("worker", "straw", "pick", ("31565D","437F7C","71A599","B4D1B2","B88B49","E8C278","6D5545")),
    unit("blade", "crest", "sword", ("683C42","A74C47","D56D51","F3AD78","B98743","F4D276","753945"), True),
    unit("shield", "helm", "shield", ("38445D","506C91","7799B7","B5C9D7","AE884E","E8CF8B","39465F"), True),
    unit("spark", "wizard", "staff", ("49365F","70508A","9F78B7","D8B8DD","C59A58","F9DA8C","50375F"), True),
    unit("guard", "horns", "spear", ("323F40","4D6157","70836C","B3BDA0","7C905B","CFD19C","374640"), face=("C4C8AD","818B77","E5E3CB")),
    unit("archer", "hood", "bow", ("323B43","4A6159","748476","B0B99A","9B7546","D6B47A","394D45"), face=("C5C5B0","888F7C","E4E4D2")),
    unit("enemy_worker", "mushroom", "spade", ("503D42","87544D","B8775D","DDA17A","9F7B4C","D8B27C","63474A"), face=("BFC2A8","838B76","E1E2C7")),
)


def box(c, x, y, w, h):
    return f"box {c} {x} {y} {w} {h}"


def points(op, c, *xy):
    return " ".join((op, c, *(str(v) for p in xy for v in p)))


def poly(c, *xy):
    return points("poly", c, *xy)


def line(c, *xy):
    return points("line", c, *xy)


def dot(c, *xy):
    return points("dot", c, *xy)


def grid(x, y, *rows):
    return f"grid {x} {y} {'/'.join(rows)}"


def offset(ops, dx, dy):
    """Move hand-drawn native pixel commands into the animation cell."""
    result = []
    for command in ops:
        parts = command.split()
        kind = parts[0]
        if kind == "grid":
            parts[1] = str(int(parts[1])+dx)
            parts[2] = str(int(parts[2])+dy)
        elif kind == "box":
            parts[2] = str(int(parts[2])+dx)
            parts[3] = str(int(parts[3])+dy)
        else:
            for i in range(2,len(parts),2):
                parts[i] = str(int(parts[i])+dx)
                parts[i+1] = str(int(parts[i+1])+dy)
        result.append(" ".join(parts))
    return result


def face(direction):
    # Front, three-quarter, profile, rear three-quarter and back. The
    # asymmetric sockets and lit cheek stay on the facing side.
    if direction == 4:
        return []
    if direction == 3:
        return [box("I",10,8,7,5),box("G",11,8,5,4),dot("F",(11,9),(12,9),(11,10))]
    if direction == 2:
        return [grid(9,8,".IIIIII.","IEFFGGI.","IEFDGGI.","IFFFGGI.","IGGFFI..",".IIII..."),
                dot("E",(10,8)),dot("D",(12,9))]
    if direction == 1:
        return [grid(9,8,".IIIIIIII..","IEEEEFFFGI.","IEDEFFDFGI.","IEFFFFFGGI.","IGFFFFGGGI.",".IIIIIIII..")]
    return [grid(9,8,".IIIIIIIIIII.","IEEEEEFFFFFGI","IEEDEFFFDFFGI","IEFFFFFFFFFGI","IGGFFGGFFGGGI",".IIIIIIIIIII.")]


def head(unit, direction):
    rear = direction >= 3
    side = direction in (1,2,3)
    # Head outlines and hats are separate hand-pixel motifs for every role.
    if unit.head == "straw":
        ops = [poly("I",(6,7),(9,4),(10,2),(20,2),(23,5),(26,7),(25,9),(7,9)),
               poly("T",(7,7),(10,4),(11,3),(20,3),(22,6),(25,7),(24,8),(8,8)),
               box("U",12,3,7,1),box("U",9,6,12,1),box("M",10,5,12,1),
               box("S",9,7,15,1),dot("U",(7,7),(8,7),(22,6))]
    elif unit.head == "crest":
        ops = [poly("I",(8,6),(11,3),(15,2),(20,3),(23,6),(24,10),(21,13),(10,13),(7,10)),
               poly("S",(9,6),(12,4),(20,4),(22,7),(23,10),(20,12),(10,12),(8,9)),
               poly("M",(9,6),(12,4),(17,4),(20,6),(19,9),(10,9)),
               line("H",(10,6),(13,4),(16,4)),box("I",14,1,6,4),
               grid(14,0,".TTTT.","TUUUTT","TUUUTT","TTTT.."),line("T",(10,10),(21,10))]
    elif unit.head == "helm":
        ops = [poly("I",(8,5),(11,2),(20,2),(23,5),(24,10),(21,13),(10,13),(7,10)),
               poly("S",(9,5),(12,3),(20,3),(22,5),(23,9),(20,12),(11,12),(8,9)),
               poly("M",(10,5),(12,3),(18,3),(21,5),(21,9),(10,9)),
               line("H",(11,4),(17,4),(19,5)),box("T",14,3,3,5),box("U",14,3,1,4),
               box("I",8,8,16,2),box("W",10,8,12,1)]
    elif unit.head == "wizard":
        ops = [poly("I",(6,10),(9,7),(12,6),(14,1),(20,0),(23,1),(20,3),(23,8),(26,10),(24,12),(7,12)),
               poly("S",(7,10),(10,8),(13,7),(15,2),(20,1),(21,1),(19,3),(22,9),(24,10),(23,11),(8,11)),
               poly("M",(11,8),(14,7),(16,2),(19,2),(17,5),(19,8)),line("H",(14,7),(16,3),(18,2)),
               box("T",12,8,10,1),dot("U",(20,1),(16,8),(17,8)),line("M",(8,10),(22,10))]
    elif unit.head == "horns":
        ops = [poly("I",(8,7),(9,4),(6,2),(7,1),(12,4),(15,3),(20,4),(24,1),(25,2),(22,6),(24,9),(21,13),(10,13)),
               poly("S",(9,7),(11,5),(16,4),(21,5),(23,9),(20,12),(11,12)),
               poly("M",(10,7),(12,5),(16,5),(19,6),(21,9),(10,9)),
               line("W",(7,2),(10,4)),line("X",(23,3),(24,2)),
               line("H",(11,6),(15,5),(19,6)),box("T",15,5,2,4)]
    elif unit.head == "hood":
        ops = [poly("I",(7,9),(8,5),(12,2),(19,2),(23,5),(24,11),(22,13),(9,13),(6,11)),
               poly("S",(8,9),(9,5),(13,3),(19,3),(22,6),(23,10),(21,12),(9,12)),
               poly("M",(10,6),(13,3),(18,3),(21,5),(20,8),(10,10)),line("H",(10,6),(13,4),(17,4)),
               box("I",10,8,12,3),box("T",10,12,12,1),dot("U",(12,12))]
    else:
        ops = [poly("I",(5,7),(8,3),(12,1),(19,1),(23,3),(26,7),(25,9),(6,9)),
               poly("S",(6,7),(9,4),(13,2),(19,2),(22,4),(25,7),(24,8),(7,8)),
               poly("M",(8,6),(10,4),(14,2),(19,2),(22,5),(23,7),(8,7)),
               line("H",(10,4),(14,3),(18,3)),box("H",12,4,3,1),dot("L",(18,4),(21,6),(9,6)),
               box("T",8,7,16,1),dot("U",(9,7),(16,7))]
    # Face behind hats. Rear helmets have a neck guard or visible seam.
    if not rear:
        ops = face(direction) + ops
        # The brim overlaps the top of the eye line. A visible face opening
        # differs between the open hats, hood and plate helmets.
        if unit.head in ("crest","helm","horns","hood"):
            opening = face(direction)
            ops += offset(opening, -1 if direction==2 else 0,0)
            if unit.head in ("crest","helm"):
                ops += [box("I",9,8,13 if direction==0 else 9,2),
                        box("W",10,8,10 if direction==0 else 6,1),
                        dot("D",(12,10),(18 if direction==0 else 15,10))]
            if unit.head=="horns":
                ops += [box("I",11,9,3,2),box("I",17 if direction==0 else 15,9,2,2),dot("D",(15,12))]
            if unit.head=="hood":
                ops += [box("I",9,8,13 if direction==0 else 9,1),box("S",9,12,12,1)]
        else:
            if unit.head=="wizard":
                ops += face(direction)
                ops += [box("I",8,8,16,1),box("T",11,8,10,1)]
            ops += [line("G",(11,12),(18 if side else 20,12))]
    else:
        ops += [poly("I",(10,8),(21,8),(22,12),(19,14),(12,14),(9,12)),
                poly("S",(11,9),(20,9),(21,12),(18,13),(12,13)),
                line("M",(12,9),(19,9)),box("H",11,10,2,2),line("T",(12,13),(19,13))]
        if direction == 3:
            ops += face(direction)
    return ops


def body(unit, direction, wet=False):
    side=direction in (1,2,3)
    rear=direction>=3
    # A shaped shoulder and a belt provide visible torso rotation.
    left,right=(11,21) if side else (9,22)
    if unit.head=="helm":
        left-=1
        right+=1
    bottom=20 if wet else 21
    ops=[poly("I",(left+2,12),(right-2,12),(right+1,15),(right-1,bottom),(left+1,bottom),(left-1,15)),
         poly("S",(left+2,13),(right-2,13),(right,15),(right-2,bottom-1),(left+1,bottom-1),(left,15)),
         poly("M",(left+2,13),(right-3,13),(right-2,16),(right-3,bottom-2),(left+1,bottom-2)),
         line("H",(left+1,15),(left+4,13),(right-4,13)),box("B",left+1,bottom-2,right-left-1,2),
         line("N",(left+2,bottom-2),(right-3,bottom-2))]
    if rear:
        ops += [box("C",left+3,14,right-left-4,bottom-15),
                line("H",(left+3,14),(left+3,bottom-3)),dot("T",(right-3,15))]
    elif unit.head in ("straw","mushroom"):
        ops += [box("T",left+3,16,right-left-5,3),line("U",(left+3,16),(right-3,16)),
                dot("E",(left+4,17)),box("B",right-4,19,3,2)]
    elif unit.head=="wizard":
        if not wet:
            ops += [poly("I",(left+2,18),(right-2,18),(right,23),(left,23)),
                    poly("S",(left+2,19),(right-2,19),(right-1,22),(left+1,22)),
                    line("M",(left+2,21),(right-2,21)),line("H",(left+2,22),(left+5,22))]
        ops += [line("H",(left+2,14),(16,18),(right-2,14)),dot("U",(16,16),(16,17)),box("T",15,bottom-2,3,1)]
    elif unit.head=="crest":
        ops += [poly("I",(left,13),(left+4,12),(left+5,15),(left+1,17)),
                poly("H",(left+1,13),(left+4,13),(left+3,15),(left+1,15)),
                line("T",(left+4,15),(right-2,19)),dot("U",(left+4,15))]
    elif unit.head=="helm":
        ops += [box("I",left,14,4,4),box("H",left+1,14,3,2),
                line("W",(left+4,14),(right-2,14)),box("T",15,15,2,4),dot("U",(15,15))]
    elif unit.head=="hood":
        ops += [line("Y",(left+2,14),(right-2,19)),line("Z",(left+3,14),(right-2,18)),
                dot("T",(right-3,18))]
    else:
        ops += [line("H",(left+2,15),(right-3,15)),line("T",(left+3,17),(right-3,17)),
                box("U",15,bottom-2,2,1)]
    return ops


def boot(hip, knee, foot, far=False):
    hx,hy=hip; kx,ky=knee; x,y=foot
    # Endpoints are soles; the leg and boot overlap by two rows.
    return [poly("I",(hx-2,hy),(hx+2,hy),(kx+2,ky),(x+1,y-2),(x+2,y-2),(x+2,y),(x-3,y),(x-3,y-2),(kx-2,ky)),
            poly("K" if far else "B",(hx-1,hy),(hx+1,hy),(kx+1,ky),(x,y-2),(x-2,y-2),(kx-1,ky)),
            box("K",x-2,y-1,4,1),dot("N",(x-2,y-2),(kx-1,ky))]


def arm(shoulder, elbow, hand, far=False):
    sx,sy=shoulder; ex,ey=elbow; hx,hy=hand
    return [line("I",(sx-1,sy),(ex-1,ey),(hx-1,hy)),
            line("I",(sx+1,sy),(ex+1,ey),(hx+1,hy)),
            line("I",(sx,sy-1),(ex,ey),(hx,hy+1)),
            line("S" if far else "M",(sx,sy),(ex,ey)),
            line("K" if far else "B",(ex,ey),(hx,hy)),
            box("I",hx-1,hy-1,3,3),dot("G" if far else "F",(hx,hy))]


def gear(unit, hand, vector, action, frame, side):
    x,y=hand
    dx,dy=vector
    if unit.gear in ("sword","spear","staff"):
        dx=round(dx*1.35)
        dy=round(dy*1.35)
    tip=(x+dx,min(y+dy,24))
    if unit.gear=="shield":
        # A compact kite shield, three rows of visible rim and fleur.
        return [poly("I",(x-5,y-5),(x+5,y-5),(x+5,y+2),(x,y+6),(x-5,y+2)),
                poly("T",(x-4,y-4),(x+4,y-4),(x+4,y+2),(x,y+5),(x-4,y+2)),
                poly("M",(x-3,y-3),(x+3,y-3),(x+3,y+1),(x,y+4),(x-3,y+1)),
                line("U",(x,y-3),(x,y+2)),line("H",(x-2,y-1),(x+2,y-1)),dot("X",(x,y-2))]
    if unit.gear=="bow":
        tip=(tip[0],min(tip[1],23))
        a=(tip[0],tip[1]-4); b=(tip[0]-2,tip[1]); c=(tip[0],tip[1]+4)
        if dx>0:
            b=(tip[0]+2,tip[1])
        ops=[line("I",a,b,c),line("Z",(a[0],a[1]+1),b,(c[0],c[1]-1)),
             line("W",a,(x,y),c),dot("U",b)]
        if action=="attack" and frame in (2,3):
            arrow=(x-9 if side else x+7,y-1)
            ops += [line("I",(x,y),arrow),line("X",(x,y-1),(arrow[0],arrow[1]-1)),
                    dot("X",(arrow[0],arrow[1]),(arrow[0]+(1 if side else -1),arrow[1]+1))]
        return ops
    ops=[line("I",(x,y),tip),line("Y",(x,y),tip)]
    if unit.gear=="sword":
        mid=(x+dx//3,y+dy//3)
        ops=[line("I",(x,y),tip),line("W",mid,tip),line("X",(mid[0],mid[1]-1),(tip[0],tip[1]-1)),
             dot("T",mid,(mid[0]+1,mid[1]),(mid[0]-1,mid[1]))]
    elif unit.gear=="spear":
        tx,ty=tip
        ops += [poly("I",(tx-2,ty+2),(tx,ty-3),(tx+2,ty+2)),poly("W",(tx-1,ty+1),(tx,ty-2),(tx+1,ty+1)),dot("X",(tx,ty-1))]
    elif unit.gear=="staff":
        tx,ty=tip
        ops += [grid(tx-2,ty-3,".III.","ITUI.","ITXTI","ITUTI",".III."),dot("A",(tx,ty-1))]
        if action=="attack" and frame==3:
            ops += [dot("U",(tx-3,ty-2),(tx+3,ty-2),(tx,ty-4)),
                    line("A",(tx-2,ty-2),(tx,ty-4),(tx+2,ty-2))]
    elif unit.gear=="pick":
        tx,ty=tip
        ops += [line("I",(tx-3,ty+1),(tx,ty-1),(tx+3,ty+1)),
                line("W",(tx-2,ty),(tx,ty-1),(tx+2,ty)),dot("X",(tx-1,ty-1))]
    else:
        tx,ty=tip
        ops += [poly("I",(tx-2,ty-2),(tx+2,ty-2),(tx+2,ty+1),(tx,ty+3),(tx-2,ty+1)),
                poly("W",(tx-1,ty-1),(tx+1,ty-1),(tx+1,ty+1),(tx,ty+2),(tx-1,ty+1)),dot("X",(tx-1,ty))]
    return ops


# Contact, compression, passing, opposite contact, compression, passing.
WALK_SIDE = (
    ((12,23,9,27),(19,23,22,25),0),
    ((12,24,10,27),(19,24,21,26),1),
    ((14,23,14,25),(17,23,17,27),-1),
    ((17,23,22,25),(12,23,9,27),0),
    ((18,24,21,26),(12,24,10,27),1),
    ((17,23,17,27),(14,23,14,25),-1),
)
WALK_FRONT = (
    ((12,23,11,27),(19,23,20,25),0),
    ((12,24,12,27),(19,24,19,26),1),
    ((13,23,13,25),(18,23,18,27),-1),
    ((12,23,11,25),(19,23,20,27),0),
    ((12,24,12,26),(19,24,19,27),1),
    ((13,23,13,27),(18,23,18,25),-1),
)
LAYERS=("cape","far_leg","far_arm","near_leg","body","head","gear","near_arm")


def pose(unit, direction, action, frame, profile, mirror=False):
    side=direction in (1,2,3)
    wet=profile=="swim"
    shift=0
    if wet:
        bob=(0,-1,0,1,0,-1,0)[frame]
        dy=6+bob
        near=((22,24),(24,19),(23,17),(24,22),(22,26),(19,24),(21,22))[frame]
        far=((9,24),(10,26),(12,24),(9,22),(7,18),(8,20),(9,24))[frame]
        result={"body":offset(body(unit,direction,True),0,dy),
                "head":offset(head(unit,direction),0,dy),
                "far_arm":arm((11,14+dy),(10,22),far,True),
                "near_arm":arm((20,14+dy),(21,22),near)}
    else:
        far_pose,near_pose,bob=((12,23,11,27),(19,23,20,27),0)
        far_hand=(9,20)
        near_hand=(22,20)
        vector=(3,-7) if side else (2,-6)
        if action=="walk":
            far_pose,near_pose,bob=(WALK_SIDE if side else WALK_FRONT)[frame]
            swing=(3,1,-2,-3,-1,2)[frame]
            far_hand=(10+swing if side else 9,20+(frame%3==1))
            near_hand=(21-swing if side else 22,20+(frame%3==1))
        elif action=="attack":
            bob=(0,-1,0,1,0,0)[frame]
            shift=(0,1,0,-2,-1,0)[frame] if side else 0
            far_pose,near_pose=((12,23,12,27),(19,23,21,27))
            if side:
                near_hand=((22,18),(23,15),(18,14),(7,18),(9,21),(19,20))[frame]
                far_hand=((11,20),(12,19),(10,18),(11,19),(12,20),(10,20))[frame]
                vector=((1,-7),(4,-7),(-5,-6),(-6,0),(-6,2),(-4,-5))[frame]
            else:
                near_hand=((22,20),(23,15),(22,13),(24,20),(23,23),(21,19))[frame]
                far_hand=((9,20),(8,18),(9,16),(8,19),(9,21),(10,21))[frame]
                vector=((2,-6),(2,-6),(2,-7),(5,-1),(4,1),(2,-5))[frame]
            if unit.gear=="shield":
                near_hand=((22,18),(20,16),(18,17),(9 if side else 23,18),(14 if side else 23,19),(22,18))[frame]
        hip_far=(13+shift,20+bob); hip_near=(18+shift,20+bob)
        f=far_pose; n=near_pose
        # Boots are never moved down with the torso bob.
        result={
            "cape": [poly("I",(12+shift,13+bob),(19+shift,13+bob),(23+shift,21+bob),(19+shift,23+bob),(10+shift,21+bob)),
                     poly("C",(13+shift,14+bob),(19+shift,14+bob),(22+shift,21+bob),(19+shift,22+bob),(11+shift,21+bob))] if unit.head in ("crest","wizard","hood") else [],
            "far_leg":boot(hip_far,(f[0],f[1]),(f[2],f[3]),True),
            "near_leg":boot(hip_near,(n[0],n[1]),(n[2],n[3])),
            "body":offset(body(unit,direction),shift,bob),
            "head":offset(head(unit,direction),shift,bob),
            "far_arm":arm((11+shift,14+bob),((11+far_hand[0])//2,18+bob),far_hand,True),
            "near_arm":arm((20+shift,14+bob),((20+near_hand[0])//2,17+bob),near_hand),
            "gear":gear(unit,near_hand,vector,action,frame,side),
        }
    # Keep all artwork on the game cell. Mirrored spin poses use the same
    # native pixel positions, with rectangles mirrored about x=15.5.
    output={}
    for layer in LAYERS:
        ops=result.get(layer,[])
        if mirror:
            reflected=[]
            for cmd in ops:
                parts=cmd.split()
                if parts[0]=="grid":
                    rows=parts[3].split("/")
                    parts[1]=str(32-int(parts[1])-len(rows[0]))
                    parts[3]="/".join(row[::-1] for row in rows)
                elif parts[0]=="box":
                    parts[2]=str(32-int(parts[2])-int(parts[4]))
                else:
                    for i in range(2,len(parts),2):
                        parts[i]=str(31-int(parts[i]))
                reflected.append(" ".join(parts))
            ops=reflected
        output[layer]=offset(ops,16,28) if not wet else ops
    return output
