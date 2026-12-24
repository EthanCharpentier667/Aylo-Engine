# The mannequin's clips, sixth pass (exec anim.py to anim5.py first): the brushes hang on the back the bristles down,
# their handles up over the shoulders, each on the side of its hand. To put one back, the hand goes up over its own
# shoulder and slides it down behind; to take it, it reaches there and pulls it out, straight into the strike.

# The brushes on the back, in the Torso bone's axes (X left, Y up, Z ahead): client/painter.luau, places.back.
BACK_MIDDLE = V((0, -0.10, -0.19))
BACK_LEAN = 20            # degrees from upright, the handle toward its hand's shoulder
GRIP = 0.754              # from the brush's middle to where the fist holds its handle
FIST = 0.07               # from the wrist to the middle of the fist
ELBOW_REST = {s: bones["Pole_Elbow." + s].head_local.copy() for s in "LR"}


def sided(v, side):
    return V(v) if side == "L" else V((-v[0], v[1], v[2]))


def elbow(f, side, at):
    """Where an elbow points, in the body's axes, given for the left arm."""
    key(f, "Pole_Elbow." + side, loc=sided(at, side) - ELBOW_REST[side], rot=(0, 0, 0))


def on_back(f, side, root=(0, 0, 0), yaw=0, up=0.0):
    """Puts the wrist of `side` at frame f where its fist holds the handle of its brush on the back, `up` metres before
    the brush is all the way down. The pose must be keyed first: the torso carries the brush."""
    a = math.radians(BACK_LEAN)
    axis = sided((math.sin(a), math.cos(a), 0), side)
    for _ in range(6):
        bpy.context.scene.frame_set(f)
        grip = pose.bones["Torso"].matrix @ (BACK_MIDDLE + axis * (GRIP + up))
        along = pose.bones["Hand." + side].matrix.to_3x3().col[1].normalized()
        hand(f, side, local(grip - along * FIST, V(root), yaw), (0, 0, 0))
    bpy.context.scene.frame_set(f)
    miss = (pose.bones["Hand." + side].matrix @ V((0, FIST, 0)) - grip).length
    if miss > 0.01:
        print("on_back: frame", f, side, "misses the handle by", round(miss, 3))


# The elbow's way: out to the side, then up ahead over the shoulder.
ELBOW_SIDE, ELBOW_HIGH, ELBOW_OVER = (1.0, 0.1, 1.25), (0.85, -0.45, 1.75), (0.55, -0.6, 1.95)


def sheathe_moves(f0, side, root, yaw, fl, fr, other=None, both=False, leaving=None):
    """Puts the brush of `side` (or both) on the back: in front of the chest at f0+5, high over the shoulder at f0+11,
    slid down behind it at f0+16 (let go), back in front at f0+21. `leaving`: a hand still on its way down (its place at
    f0+5)."""
    s = 1 if side == "L" else -1
    turn = 0 if both else 10 * s
    sides = "LR" if both else side
    rest = {"L": V(STAND_HAND_L), "R": V(STAND_HAND_R)}
    if other is not None:
        rest["R" if side == "L" else "L"] = V(other)
    lift, high, front = (0.32, -0.3, 1.2), (0.36, 0.0, 1.85), (0.36, -0.2, 1.25)
    steps = ((5, lift, ELBOW_SIDE, (3, 0, -turn * 0.6), (6, 0, turn * 0.5)),
             (11, high, ELBOW_HIGH, (-4, 0, turn), (2, 0, turn)),
             (16, high, ELBOW_OVER, (-3, 0, turn * 0.6), (8, 0, turn * 1.2)),
             (21, front, ELBOW_SIDE, (2, 0, 0), (0, 0, 0)))
    for df, at, pole, torso, head in steps:
        hands = dict(rest)
        for x in sides:
            hands[x] = sided(at, x)
        if leaving is not None and df == 5:
            hands["R" if side == "L" else "L"] = V(leaving)
        pose_(f0 + df, root=root, yaw=yaw, torso=torso, head=head, hl=hands["L"], hr=hands["R"], fl=fl, fr=fr,
              feet_world=True)
        for x in sides:
            elbow(f0 + df, x, pole)
            if df in (11, 16):
                on_back(f0 + df, x, root, yaw, up=0.24 if df == 11 else 0.0)


def build_sheathe3(name, sides):
    a = new_clip(name, 28, False)
    pose_(0)
    sheathe_moves(0, sides[0], V((0, 0, 0)), 0, FOOT_LOCAL_L, FOOT_LOCAL_R, both=len(sides) == 2)
    pose_(28)
    finish(a)


def build_draw_strike(name, side):
    """Reaches over the shoulder for the handle (7: it closes there), pulls the brush up out of the back (12) and brings
    it down onto the floor ahead in the same move (the hit, 18); follows through and recovers."""
    a = new_clip(name, 30, False)
    s = 1 if side == "L" else -1
    def place(f, mine, theirs, pole, **kw):
        mine, theirs = sided(mine, side), sided(theirs, side)
        hl, hr = (mine, theirs) if side == "L" else (theirs, mine)
        pose_(f, hl=hl, hr=hr, **kw)
        if pole:
            elbow(f, side, pole)
    pose_(0)
    place(3, (0.42, -0.2, 1.2), (-0.27, -0.04, 0.63), ELBOW_SIDE, torso=(2, 0, 4 * s), head=(0, 0, 6 * s))
    place(7, (0.26, 0.15, 1.7), (-0.28, -0.1, 0.72), ELBOW_OVER, torso=(-4, 0, 10 * s), head=(4, 0, 10 * s),
          pelvis=(0, 0, 4 * s))
    on_back(7, side)
    place(12, (0.3, 0.02, 1.95), (-0.3, -0.18, 0.85), ELBOW_HIGH, pelvis=(0, 0, 8 * s), pelvis_loc=(0, 0.02, -0.02),
          torso=(-8, 0, 20 * s), head=(0, 0, -10 * s))
    place(18, (-0.02, -0.6, 0.98), (-0.3, 0.12, 0.72), None, pelvis=(0, 0, -10 * s), pelvis_loc=(0, -0.03, -0.06),
          torso=(16, 0, -26 * s), head=(10, 0, 8 * s))
    place(21, (-0.22, -0.42, 0.72), (-0.32, 0.1, 0.7), None, pelvis=(0, 0, -12 * s), pelvis_loc=(0, -0.03, -0.07),
          torso=(20, 0, -32 * s), head=(12, 0, 10 * s))
    pose_(30)
    finish(a)


# PickUp calls sheathe_moves(76, "L", ...) and (92, "R", ...), and ends at 124: the blue goes 74 to 90, the red 92 to 108.
_moves = sheathe_moves


def build_pick_up6():
    global sheathe_moves
    def timed(f0, side, root, yaw, fl, fr, other=None, both=False):
        if side == "L":
            _moves(74, side, root, yaw, fl, fr, other=other)
            # its way back down is part of the red's first pose
            for fc in list(iter_fcurves(arm.animation_data.action)):
                for k in [k for k in fc.keyframe_points if abs(k.co.x - 95) < 0.1]:
                    fc.keyframe_points.remove(k)
        else:
            _moves(92, side, root, yaw, fl, fr, leaving=(0.36, -0.2, 1.2))
            elbow(97, "L", ELBOW_SIDE)
    sheathe_moves = timed
    try:
        build_pick_up3()
    finally:
        sheathe_moves = _moves


def build_v6():
    global AWAKE_E
    AWAKE_E = E3
    build_pick_up6()
    build_draw_strike("DrawStrikeLeft", "L"); build_draw_strike("DrawStrikeRight", "R")
    build_sheathe3("SheatheLeft", "L"); build_sheathe3("SheatheRight", "R"); build_sheathe3("SheatheBoth", "LR")
    for action in bpy.data.actions:
        fix_quats(action)
