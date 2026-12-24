# The strikes, seventh pass (exec anim.py to anim6.py first): each arm strikes on its own side, straight ahead, and comes
# back the same way, so that the brush never meets the other one, held out behind on the other side.
HIT = dict(mine=(0.17, -0.58, 1.0), theirs=(-0.34, 0.1, 0.74), torso=(14, 0, -10), pelvis=(0, 0, -5), head=(8, 0, 4))
FOLLOW = dict(mine=(0.24, -0.44, 0.8), theirs=(-0.35, 0.08, 0.72), torso=(17, 0, -12), pelvis=(0, 0, -6), head=(10, 0, 5))


def strike_pose(f, side, p, drop):
    s = 1 if side == "L" else -1
    turned = lambda r: (r[0], r[1], r[2] * s)
    mine, theirs = sided(p["mine"], side), sided(p["theirs"], side)
    hl, hr = (mine, theirs) if side == "L" else (theirs, mine)
    pose_(f, hl=hl, hr=hr, torso=turned(p["torso"]), pelvis=turned(p["pelvis"]), head=turned(p["head"]),
          pelvis_loc=(0, -0.03, drop))


def build_strike7(name, side):
    """With the brush in hand: up over its shoulder (5), down ahead (the hit, 9), back to its side."""
    a = new_clip(name, 20, False)
    pose_(0)
    strike_pose(5, side, dict(mine=(0.36, 0.14, 1.56), theirs=(-0.32, -0.02, 0.78), torso=(-6, 0, 14), pelvis=(0, 0, 5),
                              head=(0, 0, -9)), -0.03)
    elbow(5, side, ELBOW_HIGH)
    strike_pose(9, side, HIT, -0.06)
    strike_pose(12, side, FOLLOW, -0.07)
    pose_(20)
    finish(a)


def build_draw_strike7(name, side):
    build_draw_strike(name, side)
    # The same clip, its hit and follow-through on its own side.
    for f in (18, 21):
        strike_pose(f, side, HIT if f == 18 else FOLLOW, -0.06 if f == 18 else -0.07)
    finish(arm.animation_data.action)


def build_v7():
    build_draw_strike7("DrawStrikeLeft", "L"); build_draw_strike7("DrawStrikeRight", "R")
    build_strike7("StrikeLeft", "L"); build_strike7("StrikeRight", "R")
    for action in bpy.data.actions:
        fix_quats(action)
