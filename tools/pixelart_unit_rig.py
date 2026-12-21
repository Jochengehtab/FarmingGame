"""Rigged, hand-keyed game sprites for the pixelart MCP server."""
from pixelart_unit_designs import LAYERS, pose, gear, offset

ARMS = ("near_arm", "far_arm")
LEGS = ("near_leg", "far_leg")


def point(profile, x, y):
    return [x+16,y+28] if profile=="land" else [x,y]


def bind_unit(mcp, design, profile, create, clip_names):
    wet=profile=="swim"
    size=32 if wet else 64
    project=f"{design.name}-{profile}"
    p=lambda x,y:point(profile,x,y)
    dy=6 if wet else 0
    base=pose(design,0,"idle",0,profile)
    layers=[]
    for layer in LAYERS:
        image=[] if layer in (*ARMS,*LEGS) else base[layer]
        spec={"name":layer,"ops":image}
        if layer=="gear":
            spec.update(pivot=p(22,20),rotation="stable",
                        onlyIn=["base",*clip_names] if not wet else ["base"])
        elif layer in ("body","head","cape"):
            spec["rotation"]="stable"
        layers.append(spec)
    create(mcp,project,size,design.palette,layers)
    bones={
        "pelvis":{"pivot":p(16,20+dy)},
        "spine":{"parent":"pelvis","pivot":p(16,16+dy),"layers":["body"],"limit":[-20,20]},
        "neck":{"parent":"spine","pivot":p(16,12+dy),"layers":["head"],"limit":[-12,12]},
        "mantle":{"parent":"spine","pivot":p(16,13+dy),"layers":["cape"],"limit":[-18,18]},
        "near_shoulder":{"parent":"spine","pivot":p(20,14+dy)},
        "far_shoulder":{"parent":"spine","pivot":p(11,14+dy)},
    }
    limbs={}
    rest={}
    for i,layer in enumerate(ARMS):
        near=i==0
        limbs[layer]={
            "kind":"arm","parent":"body","socket":"near_shoulder" if near else "far_shoulder",
            "root":p(20 if near else 11,14+dy),"upper":4,"lower":5,
            "bend":"right" if near else "left","width":3,
            "colors":"ISMH" if near else "ISSM",
            "tip":".I./IFI/.I.",
            "correctives":[{"flex":[75,155],"at":"joint","grid":".I./IMI/.I."}],
        }
        rest[layer]=p(22 if near else 9,24 if wet else 20)
        if near and not wet:
            limbs[layer]["held"]="gear"
    if not wet:
        for i,layer in enumerate(LEGS):
            near=i==0
            name="near_hip" if near else "far_hip"
            root=p(17 if near else 15,20)
            bones[name]={"parent":"pelvis","pivot":root}
            limbs[layer]={"kind":"leg","parent":"body","socket":name,"root":root,
                          "upper":3,"lower":4,"bend":"left","width":3,
                          "colors":"IKBN" if near else "IKKB",
                          "tip":"..II./.NBBI/IIIII",
                          "flex":[0,165]}
            rest[layer]=p(20 if near else 11,26)
    mcp.call("rig",project=project,bones=bones,limbs=limbs,rest=rest)
    return project


def art_layers(design, profile, directions, variants=None):
    """Use the hand-drawn directional bind art; only the rig moves its pixels."""
    size=32 if profile=="swim" else 64
    clear=f"box - 0 0 {size} {size}"
    art={"head":{},"body":{},"cape":{}}
    if profile=="land":
        art["gear"]={}
    for i,(direction,mirror) in enumerate(directions):
        base=pose(design,direction,"idle",0,profile,mirror)
        for key in ("head","body","cape"):
            art[key][str(i)]=[clear,*base[key]]
        if profile=="land":
            # The held layer is authored at the neutral grip for every
            # direction, then the MCP moves/rotates it to the solved hand.
            action,frame=variants[i] if variants else ("idle",0)
            vector=(-3,-7) if mirror else (3,-7)
            ops=gear(design,(22,20),vector,action,frame,direction in (1,2,3) and not mirror)
            art["gear"][str(i)]=[clear,*offset(ops,16,28)]
    return art


def path(profile, positions):
    return [[i,*point(profile,x,y),*angle] for i,(x,y,*angle) in enumerate(positions)]


def static_locks(profile, count, near=20, far=11):
    return {key:[{"start":0,"end":count-1,"x":point(profile,x,0)[0]}]
            for key,x in zip(LEGS,(near,far))}


def ground(advance=0):
    return {"y":55,"advanceX":advance}


def idle(mcp, design, profile, project, name, direction, times):
    wet=profile=="swim"
    keys={"bones":{"pelvis":[[0,0,0,0]],"spine":[[0,0,0,0]],"neck":[[0,0,0,0]]},
          "ik":{"near_arm":path(profile,[(22,24 if wet else 20,0)]),
                "far_arm":path(profile,[(9,24 if wet else 20)])}}
    if not wet:
        keys["locks"]=static_locks(profile,1,19,12) if direction in (1,2,3) else static_locks(profile,1)
        if direction in (0,4):
            keys["bones"].update(near_hip=[[0,1,0,0]],far_hip=[[0,-2,0,0]])
    args={} if wet else {"ground":ground()}
    mcp.call("animate",project=project,animation=name,durations=times,replace=True,
             keys=keys,layerCels=art_layers(design,profile,[(direction,False)]),**args)


def walking(mcp, design, profile, project, name, direction, times):
    n=len(times)
    side=direction in (1,2,3)
    if side:
        speed=-4 if direction==2 else -3
        # The two worker classes share proportions. Transfer the reviewed
        # allied worker motion to the enemy worker while keeping its own art.
        if design.name=="enemy_worker" and direction==2 and (mcp.workspace/"worker-land.json").is_file():
            source,_=mcp.call("inspect",project="worker-land",animation=name)
            if source.get("timeline",{}).get("keys"):
                mcp.call("retarget",project=project,animation=name,sourceProject="worker-land",
                         sourceAnimation=name,replace=True,ground=ground(speed))
                mcp.call("animate",project=project,animation=name,
                         layerCels=art_layers(design,profile,[(direction,False)]*n))
                return
        # The gait generator computes the alternating world-space foot locks
        # and pelvis height. The handcrafted toe grid is rolled during stance.
        plan,_=mcp.call("plan_timing",project=project,durationMs=sum(times),frames=n,gait=True,advanceX=speed)
        if plan["durations"]!=times:
            raise ValueError(f"{project}/{name}: timing plan changed game frame durations")
        mcp.call("gait",project=project,animation=name,action="walk",root="pelvis",torso="spine",
                 legs=list(LEGS),arms=list(ARMS),groundY=55,advanceX=speed,
                 frames=n,ms=times[0],bob=1,lift=2,lean=-3,armSwing=20,
                 footRoll=True,replace=True)
        # Keep the held tool upright and adjust the far arm with the
        # animation's actual side-facing silhouette.
        shield_keys={"ik":{"near_arm":path(profile,[(21,18,0),(22,18,0),(23,19,0),(23,20,0),(22,19,0),(21,18,0)])}} if design.gear=="shield" else None
        mcp.call("animate",project=project,animation=name,
                 **({"keys":shield_keys} if shield_keys else {}),layerCels=art_layers(design,profile,[(direction,False)]*n))
    else:
        # Frontal/rear steps have zero horizontal world travel on the image
        # plane. Explicit alternating locks retain both grounded footprints.
        locks={"near_leg":[{"start":0,"end":2,"x":36}],
               "far_leg":[{"start":3,"end":5,"x":27}]}
        keys={
            "bones":{"pelvis":[[0,0,0,0],[1,0,1,0],[2,0,0,0],[3,0,0,0],[4,0,1,0],[5,0,0,0]],
                     "spine":[[0,0,0,-2],[3,0,0,2]],"neck":[[0,0,0,0]],
                     "near_hip":[[0,1,0,0]],"far_hip":[[0,-2,0,0]]},
            "ik":{
                "near_leg":path(profile,[(20,26),(20,26),(20,26),(20,24),(20,23),(20,25)]),
                "far_leg":path(profile,[(11,24),(11,23),(11,25),(11,26),(11,26),(11,26)]),
                "near_arm":path(profile,[(22,20,0),(22,18,-8),(22,19,0),(22,21,8),(22,22,10),(22,21,4)]),
                "far_arm":path(profile,[(9,21),(9,22),(9,21),(9,20),(9,18),(9,19)]),
            },
            "locks":locks,
        }
        if design.gear=="shield":
            keys["ik"]["near_arm"]=path(profile,[(21,18,0),(22,18,0),(23,19,0),(23,20,0),(22,19,0),(21,18,0)])
        mcp.call("animate",project=project,animation=name,durations=times,replace=True,ground=ground(),
                 keys=keys,layerCels=art_layers(design,profile,[(direction,False)]*n))


def attack(mcp, design, profile, project, name, direction, times, turns=None):
    n=len(times)
    side=direction in (1,2,3)
    if side:
        hands=[(22,19,0),(24,15,20),(20,11,-45),(12,15,-105),(15,19,-115),(21,20,-20)]
        far=[(9,20),(10,18),(10,17),(9,18),(10,20),(9,21)]
        torso=[0,5,0,-8,-5,0]
        if design.gear=="shield":
            hands=[(22,19,0),(22,17,5),(18,15,-5),(12,16,-7),(16,19,-5),(21,20,0)]
        elif design.gear=="bow":
            hands=[(22,19,0),(22,16,-5),(18,16,-10),(13,15,-8),(16,17,-5),(21,20,0)]
            far=[(9,20),(13,16),(15,15),(11,19),(9,19),(9,21)]
    else:
        hands=[(22,19,0),(23,15,15),(22,11,-20),(26,16,65),(24,20,70),(21,20,15)]
        far=[(9,20),(8,17),(9,16),(9,18),(9,19),(10,21)]
        torso=[0,-4,0,7,4,0]
        if design.gear=="shield":
            hands=[(22,19,0),(22,17,2),(22,14,-5),(25,16,5),(23,19,3),(21,20,0)]
        elif design.gear=="bow":
            hands=[(22,19,0),(22,16,0),(23,14,0),(25,16,0),(23,18,0),(21,20,0)]
            far=[(9,20),(13,16),(15,15),(11,19),(9,19),(9,21)]
    shifts=[0,0,0,-1 if side else 0,0,0]
    directions=turns or [(direction,False)]*n
    shoulders={"near_shoulder":[],"far_shoulder":[]}
    if turns:
        # Turn the torso art on each key pose while the weapon stays held
        # by the same arm. Swap shoulder positions in the mirrored views.
        hands=[]; far=[]
        for i,(facing,mirror) in enumerate(directions):
            hand=(22,18,0) if facing in (0,4) else (19,18,-8 if design.gear=="shield" else -60)
            other=(9,20) if facing in (0,4) else (10,18)
            if mirror:
                hand=(31-hand[0],hand[1],-hand[2])
                other=(31-other[0],other[1])
            hands.append(hand);far.append(other)
            shoulders["near_shoulder"].append([i,-9 if mirror else 0,0,0])
            shoulders["far_shoulder"].append([i,9 if mirror else 0,0,0])
        torso=[0,-5,-3,0,3,5]
    keys={"bones":{"pelvis":[[i,shifts[i],0,0] for i in range(n)],
                   "spine":[[i,0,0,torso[i]] for i in range(n)],
                   "neck":[[i,0,0,-torso[i]//2] for i in range(n)]},
          "ik":{"near_arm":path(profile,hands),"far_arm":path(profile,far)},
          "locks":static_locks(profile,n,19,12) if side or turns else static_locks(profile,n)}
    if turns:
        keys["bones"].update(shoulders)
    elif side and design.gear not in ("shield","bow"):
        # A continuous forward-kinematic arc for a swung tool: shoulder angle,
        # elbow bend, and independently keyed weapon pitch at the wrist.
        del keys["ik"]["near_arm"]
        keys["fk"]={"near_arm":[[0,-25,25,0],[1,-100,15,25],[2,-165,15,-35],
                                  [3,140,15,-100],[4,60,25,-115],[5,-20,30,-15]]}
    if direction in (0,4) and not turns:
        keys["bones"].update(near_hip=[[0,1,0,0]],far_hip=[[0,-2,0,0]])
    art=art_layers(design,profile,directions,[("attack",i) for i in range(n)])
    mcp.call("animate",project=project,animation=name,durations=times,replace=True,ground=ground(),keys=keys,layerCels=art)


def swimming(mcp, design, profile, project, name, direction, times):
    n=len(times)
    near=[(23,19),(24,17),(24,22),(22,25),(19,24),(21,22)]
    far=[(9,25),(12,24),(8,23),(7,18),(8,20),(9,23)]
    body=[-1,0,1,0,-1,0]
    keys={"bones":{"pelvis":[[i,0,b,0] for i,b in enumerate(body)],
                   "spine":[[0,0,0,-3],[3,0,0,3]],"neck":[[0,0,0,0]]},
          "ik":{"near_arm":path(profile,near),"far_arm":path(profile,far)}}
    mcp.call("animate",project=project,animation=name,durations=times,replace=True,keys=keys,
             layerCels=art_layers(design,profile,[(direction,False)]*n))


def plan_attack(mcp, project, name, times, workspace):
    """Save actual blocked poses and apply a six-frame editable pose plan."""
    labels=("ready","windup","raise","impact","follow","recover")
    poses=[{"frame":i,"pose":name+"_"+label} for i,label in enumerate(labels)]
    mcp.call("save_pose",project=project,animation=name,poses=poses,replace=True)
    # Save the directional source cels and keys before the pose plan replaces
    # the clip. The tool retains the poses in its library for later retargeting.
    data,_=mcp.call("inspect",project=project,animation=name)
    timeline=data["timeline"]
    main=[poses[i] for i in (0,1,3,5)]
    locks=timeline["keys"]["locks"]
    mcp.call("pose_plan",project=project,animation=name,stage="block",main=main,
             durations=times,ground=timeline["ground"],locks=locks,replace=True)
    mcp.call("animate",project=project,animation=name,layerCels=timeline.get("layerCels",{}))
    mcp.call("pose_plan",project=project,animation=name,stage="breakdown",breakdowns=[poses[2],poses[4]])
    _,images=mcp.call("pose_plan",project=project,animation=name,stage="tween",interpolation="smooth")
    previews=workspace/"reviews"/project
    previews.mkdir(parents=True,exist_ok=True)
    for i,image in enumerate(images):
        (previews/f"{name}-pose-plan-{i}.png").write_bytes(image)


def build_rigged_unit(mcp, design, profile, create, clips, durations, *, pose_plan=True):
    entries=list(clips(design.name,profile))
    project=bind_unit(mcp,design,profile,create,[name for name,_ in entries])
    for name,items in entries:
        times=durations(items)
        row=items[0][0]
        if name.startswith("idle_"):
            idle(mcp,design,profile,project,name,row,times)
        elif name.startswith("walk_"):
            walking(mcp,design,profile,project,name,row,times)
        elif name.startswith("swim_"):
            swimming(mcp,design,profile,project,name,row,times)
        elif name=="spin":
            turns=[(item[4],item[5]) for item in items]
            attack(mcp,design,profile,project,name,0,times,turns)
        else:
            attack(mcp,design,profile,project,name,row,times)
            if pose_plan and name=="attack_left":
                plan_attack(mcp,project,name,times,mcp.workspace)
    return project
