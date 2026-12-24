# The mannequin's clips, third pass (exec anim.py and anim2.py first). The hands follow the forearms (their Copy
# Rotation is off): a wrist bends by the Hand bone's own rotation, about its X (+ lifts the back of the hand). The body can turn (Root's yaw) and the hands and
# feet can be given in the world (the armature's space), so feet stay planted while the body moves and turns.
#
# Awaken: hung on the stand, it wakes, struggles on the rod (the game shakes the camera and raises dust), pulls itself
# off, drops on the base, stumbles forward and to its right, falls on its knees, its hands, its chest; gets up, looks
# at its hands, at itself, at the room. PickUp: it turns around to the brushes lying by the stand, crouches, takes
# them by their handles, stands, and puts them on its back one after the other. DrawStrike*: takes a brush off the
# back and strikes with it in one move. Sheathe*: bends the arm to put a brush back behind it.
from mathutils import Matrix

for side in ("L", "R"):
    for c in pose.bones["Hand." + side].constraints:
        if c.type == 'COPY_ROTATION':
            c.influence = 0.0

AWAKE_E = V((-0.35, -0.9, 0))    # where Awaken leaves the body (the game moves the entity there, in its axes)
PICK_P = V((0.35, -1.03, 0))     # where PickUp leaves it, turned around (yaw 180)
BASE_TOP = 0.138                 # the stand's base, 0.233 in radius

# The brushes lying on the floor (the game's places, in the armature's space): their wrists' places to take them.
WRIST_BLUE = V((0.242, -0.74, 0.1))
WRIST_RED = V((0.46, -0.75, 0.13))
# Behind the hips, a little out: where a hand leaves a brush on the back.
BACK_L = V((0.4, 0.2, 0.55))
BACK_R = V((-0.4, 0.2, 0.55))
FOOT_LOCAL_L = FOOT_L + V((0.02, 0, 0))
FOOT_LOCAL_R = FOOT_R + V((-0.02, 0.03, 0))


def rotz(deg):
    return Matrix.Rotation(math.radians(deg), 3, 'Z')


def local(world, root, yaw):
    """A place in the world as the body at `root`, turned by `yaw`, sees it."""
    return rotz(-yaw) @ (V(world) - V(root))


def world(loc, root, yaw):
    return V(root) + rotz(yaw) @ V(loc)


def wrist(frame, side, rot=(0, 0, 0)):
    pb = pose.bones["Hand." + side]
    pb.rotation_euler = [math.radians(a) for a in rot]
    pb.keyframe_insert("rotation_euler", frame=frame)


def pose_(f, root=(0, 0, 0), yaw=0, pelvis=(0, 0, 0), pelvis_loc=(0, 0, -0.015), torso=(2, 0, 0), head=(-2, 0, 0),
          hl=None, hr=None, hands_world=False, fl=None, fr=None, feet_world=False, rfl=(0, 0, 0), rfr=(0, 0, -8),
          wl=(0, 0, 0), wr=(0, 0, 0)):
    """A whole pose. Hands and feet are in the body's axes (relative to the root), or in the world."""
    key(f, "Root", loc=root, rot=(0, 0, yaw))
    key(f, "Pelvis", loc=pelvis_loc, rot=pelvis)
    key(f, "Torso", rot=torso)
    key(f, "Head", rot=head)
    hl = V(hl) if hl is not None else (world(STAND_HAND_L, root, yaw) if hands_world else V(STAND_HAND_L))
    hr = V(hr) if hr is not None else (world(STAND_HAND_R, root, yaw) if hands_world else V(STAND_HAND_R))
    if hands_world:
        hl, hr = local(hl, root, yaw), local(hr, root, yaw)
    hand(f, "L", hl, (0, 0, 0))
    hand(f, "R", hr, (0, 0, 0))
    fl = V(fl) if fl is not None else (world(FOOT_LOCAL_L, root, yaw) if feet_world else FOOT_LOCAL_L)
    fr = V(fr) if fr is not None else (world(FOOT_LOCAL_R, root, yaw) if feet_world else FOOT_LOCAL_R)
    if feet_world:
        fl, fr = local(fl, root, yaw), local(fr, root, yaw)
    foot(f, "L", fl, rfl)
    foot(f, "R", fr, rfr)
    wrist(f, "L", wl)
    wrist(f, "R", wr)
    poles(f)


# --- Awaken ---------------------------------------------------------------------------------------------------------

H = V((0, 0, HANG))
HANG_HL, HANG_HR = V((0.19, -0.03, 0.6)), V((-0.19, -0.03, 0.6))
HANG_FL, HANG_FR = FOOT_L + V((0.01, 0.04, 0.03)), FOOT_R + V((-0.01, 0.04, 0.03))
ROD_HL, ROD_HR = V((0.06, -0.08, 0.68)), V((-0.06, -0.08, 0.68))   # both hands round the rod, between the thighs
TOES = (40, 0, 0)


def hang(f, root=H, pelvis=(0, 0, 0), torso=(4, 0, 0), head=(14, 0, 0), hl=HANG_HL, hr=HANG_HR, fl=HANG_FL, fr=HANG_FR,
         toes=TOES, wl=(0, 0, 0), wr=(0, 0, 0)):
    pose_(f, root=root, pelvis=pelvis, pelvis_loc=(0, 0, 0), torso=torso, head=head, hl=hl, hr=hr, fl=fl, fr=fr,
          rfl=toes, rfr=toes, wl=wl, wr=wr)


def kick(dx, dy, dz):
    return V((dx, dy, dz))


def build_awaken3():
    a = new_clip("Awaken", 288, False)
    # Lifeless, swaying; two twitches.
    hang(0)
    hang(8, pelvis=(0, 0, 1.0), head=(15, 0, 2))
    hang(12, hr=HANG_HR + V((-0.02, -0.05, 0.12)), wr=(-30, 0, 0))
    hang(16)
    hang(20, hl=HANG_HL + V((0.02, -0.05, 0.12)), wl=(-30, 0, 0), head=(12, 0, -3))
    hang(24)
    # A first breath; the head lifts, looks down at itself.
    hang(32, torso=(-4, 0, 0), head=(4, 0, 0))
    hang(42, torso=(0, 0, 0), head=(-4, 0, 0), toes=(30, 0, 0))
    hang(50, torso=(8, 0, 0), head=(32, 0, 0), toes=(30, 0, 0))
    # It finds the rod and struggles on it: jerks one way and the other, kicks, pulls, falls back on the tip.
    hang(56, torso=(12, 0, 0), head=(30, 0, 0), hl=ROD_HL, hr=ROD_HR, wl=(-40, 0, 0), wr=(-40, 0, 0))
    jerks = [
        (62, 0.03, (8, 0, -16), (0, 0, 8), kick(0, -0.12, 0.12), kick(0, 0.05, 0)),
        (68, -0.03, (10, 0, 16), (0, 0, -8), kick(0, 0.05, 0), kick(0, -0.14, 0.1)),
        (74, 0.02, (6, 0, -12), (0, 0, 6), kick(0, -0.1, 0.14), kick(0, 0.0, 0.02)),
        (80, 0.0, (16, 0, 0), (0, 0, 0), kick(0, 0.02, 0.06), kick(0, 0.02, 0.06)),   # pulls up...
        (86, 0.0, (4, 0, 0), (0, 0, 0), kick(0, 0.03, 0), kick(0, 0.03, 0)),         # ...and drops back
        (92, -0.04, (12, 0, 20), (0, 0, -10), kick(0, 0.06, 0), kick(0, -0.16, 0.14)),
        (97, 0.04, (12, 0, -20), (0, 0, 10), kick(0, -0.16, 0.14), kick(0, 0.06, 0)),
    ]
    for f, dx, torso, pelvis, kl, kr in jerks:
        up = 0.05 if f == 80 else 0.0
        hl = ROD_HL + V((0, 0, -up)); hr = ROD_HR + V((0, 0, -up))
        hang(f, root=H + V((dx, 0, up)), torso=torso, pelvis=pelvis, head=(torso[0] + 10, 0, -torso[2] * 0.5),
             hl=hl, hr=hr, fl=HANG_FL + kl, fr=HANG_FR + kr, wl=(-40, 0, 0), wr=(-40, 0, 0))
    # It pushes on the rod with both hands: the pelvis rises over the tip (0.98).
    up = 0.1
    hang(103, root=H + V((0, 0.02, up)), torso=(18, 0, 0), head=(28, 0, 0), hl=ROD_HL + V((0, 0, -up - 0.05)),
         hr=ROD_HR + V((0, 0, -up - 0.05)), fl=HANG_FL + V((0, 0.08, 0.06)), fr=HANG_FR + V((0, 0.08, 0.06)),
         wl=(-50, 0, 0), wr=(-50, 0, 0))
    # Off the tip, forward: it drops onto the base, the knees giving.
    root = V((-0.03, -0.14, 0.24))
    pose_(107, root=root, pelvis=(10, 0, 0), pelvis_loc=(0, 0, 0), torso=(14, 0, 0), head=(10, 0, 0),
          hl=(0.5, -0.25, 0.95), hr=(-0.5, -0.25, 0.95), fl=FOOT_L + V((0.02, 0.0, 0.0)), fr=FOOT_R + V((-0.02, 0.02, 0.0)),
          rfl=(20, 0, 0), rfr=(20, 0, 0))
    root = V((-0.05, -0.16, BASE_TOP - 0.1))
    fl_base = V((0.03, -0.16, FOOT_L.z + BASE_TOP)); fr_base = V((-0.13, -0.13, FOOT_R.z + BASE_TOP))
    pose_(111, root=root, pelvis=(18, 0, -4), torso=(16, 0, 4), head=(-6, 0, 0), hl=(0.62, -0.25, 1.0),
          hr=(-0.62, -0.2, 1.02), fl=fl_base, fr=fr_base, feet_world=True, rfl=(0, 0, 0), rfr=(0, 0, -8))
    # Off the base's edge: the right foot goes down to the floor ahead, too far; it lurches.
    root = V((-0.14, -0.36, -0.04))
    fr1 = V((-0.24, -0.5, FOOT_R.z))
    pose_(117, root=root, pelvis=(24, 0, -8), torso=(20, 0, 6), head=(-14, 0, 0), hl=(0.66, -0.3, 1.1),
          hr=(-0.55, -0.45, 0.85), fl=fl_base + V((0, -0.03, 0.04)), fr=fr1, feet_world=True, rfl=(30, 0, 0))
    # The left foot catches, too late: the body goes on.
    root = V((-0.24, -0.6, -0.14))
    fl1 = V((-0.17, -0.72, FOOT_L.z))
    pose_(123, root=root, pelvis=(36, 0, -6), torso=(26, 0, 4), head=(-24, 0, 0), hl=(0.42, -0.5, 0.75),
          hr=(-0.4, -0.55, 0.7), fl=fl1, fr=fr1 + V((0, 0, 0.03)), feet_world=True, rfr=(40, 0, 0), wl=(-20, 0, 0),
          wr=(-20, 0, 0))
    # Knees on the floor (the game puffs dust at 129).
    R = V((-0.35, -0.78, -0.4))
    pose_(129, root=R, pelvis=(44, 0, -4), torso=(30, 0, 0), head=(-30, 0, 0), hl=(-0.12, -1.25, 0.25),
          hr=(-0.58, -1.25, 0.25), hands_world=True, fl=(-0.25, -0.34, 0.06), fr=(-0.45, -0.36, 0.06), feet_world=True,
          rfl=(-80, 0, 0), rfr=(-80, 0, 0), wl=(-40, 0, 0), wr=(-40, 0, 0))
    # Hands on the floor (133); the elbows give and the chest goes down (138), the head turned aside.
    pose_(133, root=R + V((0, -0.04, -0.02)), pelvis=(64, 0, 0), torso=(14, 0, 0), head=(-46, 0, 0),
          hl=(-0.12, -1.38, 0.04), hr=(-0.58, -1.38, 0.04), hands_world=True, fl=(-0.25, -0.34, 0.06),
          fr=(-0.45, -0.36, 0.06), feet_world=True, rfl=(-80, 0, 0), rfr=(-80, 0, 0), wl=(60, 0, 0), wr=(60, 0, 0))
    pose_(138, root=R + V((0, -0.1, -0.08)), pelvis=(72, 0, 0), torso=(30, 0, 0), head=(-20, 0, 30),
          hl=(-0.05, -1.3, 0.06), hr=(-0.65, -1.3, 0.06), hands_world=True, fl=(-0.25, -0.34, 0.06),
          fr=(-0.45, -0.36, 0.06), feet_world=True, rfl=(-80, 0, 0), rfr=(-80, 0, 0), wl=(70, 0, 0), wr=(70, 0, 0))
    pose_(143, root=R + V((0, -0.08, -0.06)), pelvis=(70, 0, 0), torso=(26, 0, 0), head=(-22, 0, 28),
          hl=(-0.05, -1.3, 0.06), hr=(-0.65, -1.3, 0.06), hands_world=True, fl=(-0.25, -0.34, 0.06),
          fr=(-0.45, -0.36, 0.06), feet_world=True, rfl=(-80, 0, 0), rfr=(-80, 0, 0), wl=(70, 0, 0), wr=(70, 0, 0))
    # Down a moment, breathing; then it pushes itself up onto its hands and knees.
    pose_(156, root=R + V((0, -0.08, -0.07)), pelvis=(70, 0, 0), torso=(28, 0, 0), head=(-20, 0, 26),
          hl=(-0.05, -1.3, 0.06), hr=(-0.65, -1.3, 0.06), hands_world=True, fl=(-0.25, -0.34, 0.06),
          fr=(-0.45, -0.36, 0.06), feet_world=True, rfl=(-80, 0, 0), rfr=(-80, 0, 0), wl=(70, 0, 0), wr=(70, 0, 0))
    four = R + V((0, -0.02, 0.03))
    for f, headz, breathe in ((170, 0, 0), (178, 14, 1), (184, -14, 0), (190, 0, 1)):
        pose_(f, root=four, pelvis=(76, 0, 0), pelvis_loc=(0, 0, -0.01 * breathe), torso=(8 + 3 * breathe, 0, 0),
              head=(-30, 0, headz), hl=(-0.12, -1.38, 0.04), hr=(-0.58, -1.38, 0.04), hands_world=True,
              fl=(-0.25, -0.34, 0.06), fr=(-0.45, -0.36, 0.06), feet_world=True, rfl=(-80, 0, 0), rfr=(-80, 0, 0),
              wl=(60, 0, 0), wr=(60, 0, 0))
    # A foot forward, a hand on its knee; it rises, wobbling, arms out.
    root = V((-0.35, -0.86, -0.26))
    pose_(204, root=root, pelvis=(30, 0, 0), torso=(16, 0, 0), head=(-10, 0, 0), hl=(-0.15, -1.12, 0.38),
          hr=(-0.6, -1.25, 0.04), hands_world=True, fl=(-0.26, -1.1, FOOT_L.z), fr=(-0.45, -0.38, 0.06), feet_world=True,
          rfr=(-80, 0, 0), wl=(-50, 0, 0), wr=(60, 0, 0))
    E = AWAKE_E
    fl_e = world(FOOT_LOCAL_L, E, 0); fr_e = world(FOOT_LOCAL_R, E, 0)
    pose_(218, root=E + V((0, 0.02, -0.08)), pelvis=(12, 0, 0), torso=(10, 0, 0), head=(0, 0, 0),
          hl=(0.6, -0.12, 0.95), hr=(-0.6, -0.12, 0.95), fl=fl_e, fr=fr_e + V((0, 0.05, 0)), feet_world=True,
          wl=(-20, 0, 0), wr=(-20, 0, 0))
    pose_(226, root=E, torso=(-2, 0, 6), pelvis=(0, 0, -4), head=(0, 0, -6), hl=(0.62, -0.05, 1.04), hr=(-0.63, -0.05, 1.0),
          fl=fl_e, fr=fr_e, feet_world=True)
    pose_(234, root=E, torso=(0, 0, -5), pelvis=(0, 0, 3), head=(0, 0, 4), hl=(0.46, -0.04, 0.86), hr=(-0.46, -0.04, 0.86),
          fl=fl_e, fr=fr_e, feet_world=True)
    # It looks at its hands, turns them; looks down at itself; a glance at the room; then at the brushes.
    pose_(246, root=E, torso=(6, 0, 0), head=(26, 0, 0), hl=(0.16, -0.34, 1.05), hr=(-0.16, -0.34, 1.05),
          fl=fl_e, fr=fr_e, feet_world=True, wl=(0, 0, 0), wr=(0, 0, 0))
    pose_(256, root=E, torso=(6, 0, 0), head=(24, 0, 4), hl=(0.18, -0.33, 1.07), hr=(-0.15, -0.35, 1.03),
          fl=fl_e, fr=fr_e, feet_world=True, wl=(0, 80, 0), wr=(0, -80, 0))
    pose_(264, root=E, torso=(10, 0, 0), head=(36, 0, 0), fl=fl_e, fr=fr_e, feet_world=True)
    pose_(274, root=E, torso=(0, 0, 14), head=(-4, 0, 34), fl=fl_e, fr=fr_e, feet_world=True)
    pose_(288, root=E, torso=(6, 0, 10), head=(30, 0, 30), fl=fl_e, fr=fr_e, feet_world=True)
    finish(a)


# --- PickUp ---------------------------------------------------------------------------------------------------------

def build_pick_up3():
    """From Awaken's end (the entity has moved there, so its root starts at 0): turns around to the brushes, takes them
    (blue at 44, red at 48), stands, and puts them on its back (blue let go at 90, red at 106). Ends at PICK_P - E,
    turned 180 degrees."""
    a = new_clip("PickUp", 124, False)
    P = PICK_P - AWAKE_E
    roots = [V((0, 0, 0)) + P * (k / 3) for k in range(4)]
    yaws = [0, 60, 120, 180]
    cfg = lambda k, foot_: world(foot_, roots[k], yaws[k])
    lift = V((0, 0, 0.08))
    pose_(0, torso=(6, 0, 10), head=(30, 0, 30))
    # Steps, turning left: the left foot (10), the right (18), the left (26), the right (32).
    pose_(5, root=roots[0] + P * 0.08, yaw=12, torso=(4, 0, 16), head=(10, 0, 30),
          fl=(cfg(0, FOOT_LOCAL_L) + cfg(1, FOOT_LOCAL_L)) / 2 + lift, fr=cfg(0, FOOT_LOCAL_R), feet_world=True,
          rfl=(0, 0, 30), rfr=(0, 0, -8))
    pose_(10, root=roots[1], yaw=yaws[1], torso=(3, 0, 12), head=(4, 0, 24), fl=cfg(1, FOOT_LOCAL_L),
          fr=cfg(0, FOOT_LOCAL_R), feet_world=True, rfl=(0, 0, 0), rfr=(0, 0, -68))
    pose_(14, root=(roots[1] + roots[2]) / 2, yaw=90, torso=(3, 0, 12), head=(4, 0, 24), fl=cfg(1, FOOT_LOCAL_L),
          fr=(cfg(0, FOOT_LOCAL_R) + cfg(2, FOOT_LOCAL_R)) / 2 + lift, feet_world=True, rfl=(0, 0, -30), rfr=(0, 0, -40))
    pose_(18, root=roots[2], yaw=yaws[2], torso=(3, 0, 12), head=(8, 0, 22), fl=cfg(1, FOOT_LOCAL_L),
          fr=cfg(2, FOOT_LOCAL_R), feet_world=True, rfl=(0, 0, -60), rfr=(0, 0, -8))
    pose_(22, root=(roots[2] + roots[3]) / 2, yaw=150, torso=(4, 0, 6), head=(14, 0, 12),
          fl=(cfg(1, FOOT_LOCAL_L) + cfg(3, FOOT_LOCAL_L)) / 2 + lift, fr=cfg(2, FOOT_LOCAL_R), feet_world=True,
          rfl=(0, 0, -30), rfr=(0, 0, -38))
    pose_(26, root=roots[3], yaw=180, torso=(6, 0, 2), head=(24, 0, 0), fl=cfg(3, FOOT_LOCAL_L),
          fr=cfg(2, FOOT_LOCAL_R), feet_world=True, rfr=(0, 0, -68))
    pose_(30, root=roots[3], yaw=180, torso=(8, 0, 0), head=(30, 0, 0), fl=cfg(3, FOOT_LOCAL_L),
          fr=(cfg(2, FOOT_LOCAL_R) + cfg(3, FOOT_LOCAL_R)) / 2 + lift, feet_world=True, rfr=(0, 0, -38))
    fl_p, fr_p = cfg(3, FOOT_LOCAL_L) + rotz(180) @ V((0.05, 0, 0)), cfg(3, FOOT_LOCAL_R) + rotz(180) @ V((-0.05, 0.06, 0))
    pose_(34, root=roots[3], yaw=180, torso=(10, 0, 0), head=(34, 0, 0), fl=fl_p, fr=fr_p, feet_world=True)
    # Crouches, reaching down for the handles; takes the blue (44), then the red (48).
    Pw = roots[3]
    WB, WR = WRIST_BLUE - AWAKE_E, WRIST_RED - AWAKE_E   # the clip's root starts where Awaken left the body
    crouch = Pw + V((0, 0, -0.36))
    pose_(40, root=crouch + V((0, 0, 0.06)), yaw=180, pelvis=(22, 0, 0), torso=(28, 0, 0), head=(16, 0, 0),
          hl=WB + V((0, 0, 0.12)), hr=WR + V((0, 0, 0.12)), hands_world=True, fl=fl_p, fr=fr_p,
          feet_world=True, wl=(-30, 0, 0), wr=(-30, 0, 0))
    pose_(44, root=crouch, yaw=180, pelvis=(26, 0, 2), torso=(30, 0, 4), head=(14, 0, 6), hl=WB,
          hr=WR + V((0, 0, 0.05)), hands_world=True, fl=fl_p, fr=fr_p, feet_world=True, wl=(-20, 0, 0),
          wr=(-30, 0, 0))
    pose_(48, root=crouch, yaw=180, pelvis=(26, 0, -2), torso=(30, 0, -4), head=(14, 0, -6), hl=WB + V((0, 0, 0.02)),
          hr=WR, hands_world=True, fl=fl_p, fr=fr_p, feet_world=True, wl=(-20, 0, 0), wr=(-20, 0, 0))
    # Stands with them, looks at them.
    pose_(62, root=Pw, yaw=180, torso=(6, 0, 0), head=(22, 0, 0), hl=(0.28, -0.22, 0.78), hr=(-0.28, -0.22, 0.78),
          fl=fl_p, fr=fr_p, feet_world=True)
    pose_(72, root=Pw, yaw=180, torso=(6, 0, 0), head=(26, 0, 8), hl=(0.26, -0.28, 0.86), hr=(-0.28, -0.22, 0.8),
          fl=fl_p, fr=fr_p, feet_world=True)
    # The blue on its back: the elbow bends, the hand goes up beside it and back, behind the hip, and lets go (90).
    sheathe_moves(76, "L", Pw, 180, fl_p, fr_p, other=(-0.28, -0.22, 0.8))
    sheathe_moves(92, "R", Pw, 180, fl_p, fr_p, other=None)
    pose_(124, root=Pw, yaw=180, fl=fl_p, fr=fr_p, feet_world=True)
    finish(a)


def sheathe_moves(f0, side, root, yaw, fl, fr, other=None, both=False):
    """Puts the brush of `side` (or both) on the back from frame f0: forearm up at f0+5, past the side at f0+10, behind
    the hip at f0+14 (let go), back down at f0+22 (if nothing follows)."""
    s = 1 if side == "L" else -1
    turn = 0 if both else 10 * s
    lift = (0.3 * s, -0.22, 1.02); past = (0.42 * s, 0.02, 0.86); back = BACK_L if side == "L" else BACK_R
    def hands(at):
        if both:
            return V(at), V((-at[0], at[1], at[2]))
        h = V(at)
        o = V(other) if other is not None else V(STAND_HAND_R if side == "L" else STAND_HAND_L)
        return (h, o) if side == "L" else (o, h)
    for df, at, torso, w in ((5, lift, (2, 0, -turn * 0.6), 40), (10, past, (-2, 0, turn), 10), (14, back, (-6, 0, turn * 1.4), -20)):
        hl, hr = hands(at)
        pose_(f0 + df, root=root, yaw=yaw, torso=torso, head=(0, 0, turn * 1.2), hl=hl, hr=hr, fl=fl, fr=fr,
              feet_world=True, wl=(-abs(w), 0, 0) if (both or side == "L") else (0, 0, 0),
              wr=(-abs(w), 0, 0) if (both or side == "R") else (0, 0, 0))


# --- In play --------------------------------------------------------------------------------------------------------

def build_sheathe3(name, sides):
    """Puts back what it holds: the arm bends up, then back past the side, the hand behind the hip at 14 (let go)."""
    a = new_clip(name, 22, False)
    pose_(0)
    both = len(sides) == 2
    fl, fr = FOOT_LOCAL_L, FOOT_LOCAL_R
    sheathe_moves(0, sides[0], V((0, 0, 0)), 0, fl, fr, both=both)
    pose_(22)
    finish(a)


def build_draw_strike(name, side):
    """Takes the brush of `side` off its back (the hand behind the hip at 5, it closes there) and, in the same move,
    swings it up over the shoulder (11) and down onto the floor ahead (the hit, 16); follows through and recovers."""
    a = new_clip(name, 28, False)
    s = 1 if side == "L" else -1
    other = "R" if side == "L" else "L"
    def m(v): return v if side == "L" else mirror(v)
    def place(f, mine, theirs, **kw):
        hl, hr = (mine, theirs) if side == "L" else (theirs, mine)
        pose_(f, hl=hl, hr=hr, **kw)
    pose_(0)
    back = BACK_L if side == "L" else BACK_R
    place(5, back, V(m((-0.27, -0.06, 0.68))), torso=(-6, 0, 12 * s), head=(0, 0, 16 * s), pelvis=(0, 0, 4 * s))
    place(11, V(m((0.3, 0.14, 1.5))), V(m((-0.3, -0.18, 0.85))), pelvis=(0, 0, 8 * s), pelvis_loc=(0, 0.02, -0.03),
          torso=(-8, 0, 24 * s), head=(0, 0, -12 * s))
    place(16, V(m((-0.02, -0.6, 0.98))), V(m((-0.3, 0.12, 0.72))), pelvis=(0, 0, -10 * s), pelvis_loc=(0, -0.03, -0.06),
          torso=(16, 0, -26 * s), head=(10, 0, 8 * s))
    place(19, V(m((-0.22, -0.42, 0.72))), V(m((-0.32, 0.1, 0.7))), pelvis=(0, 0, -12 * s), pelvis_loc=(0, -0.03, -0.07),
          torso=(20, 0, -32 * s), head=(12, 0, 10 * s))
    pose_(28)
    finish(a)


def build_strike3(name, side):
    """With the brush in hand already: up behind the shoulder (5), down onto the floor ahead (the hit, 9)."""
    a = new_clip(name, 20, False)
    s = 1 if side == "L" else -1
    def m(v): return v if side == "L" else mirror(v)
    def place(f, mine, theirs, **kw):
        hl, hr = (mine, theirs) if side == "L" else (theirs, mine)
        pose_(f, hl=hl, hr=hr, **kw)
    pose_(0)
    place(5, V(m((0.3, 0.16, 1.52))), V(m((-0.3, -0.18, 0.85))), pelvis=(0, 0, 8 * s), pelvis_loc=(0, 0.02, -0.03),
          torso=(-6, 0, 22 * s), head=(0, 0, -14 * s))
    place(9, V(m((-0.02, -0.6, 0.98))), V(m((-0.3, 0.12, 0.72))), pelvis=(0, 0, -10 * s), pelvis_loc=(0, -0.03, -0.06),
          torso=(16, 0, -26 * s), head=(10, 0, 8 * s))
    place(12, V(m((-0.22, -0.42, 0.72))), V(m((-0.32, 0.1, 0.7))), pelvis=(0, 0, -12 * s), pelvis_loc=(0, -0.03, -0.07),
          torso=(20, 0, -32 * s), head=(12, 0, 10 * s))
    pose_(20)
    finish(a)


def build_idle3():
    a = new_clip("Idle", 48, True)
    pose_(0); pose_(24, pelvis_loc=(0, 0, -0.025), torso=(4, 0, 0), head=(-3, 0, 0), hl=V(STAND_HAND_L) + V((0, 0, 0.006)),
                     hr=V(STAND_HAND_R) + V((0, 0, 0.006))); pose_(48)
    finish(a)


def build_v3():
    build_awaken3(); build_pick_up3(); build_idle3()
    build_draw_strike("DrawStrikeLeft", "L"); build_draw_strike("DrawStrikeRight", "R")
    build_strike3("StrikeLeft", "L"); build_strike3("StrikeRight", "R")
    build_sheathe3("SheatheLeft", "L"); build_sheathe3("SheatheRight", "R"); build_sheathe3("SheatheBoth", "LR")
    for n in ("DrawLeft", "DrawRight"):
        if bpy.data.actions.get(n):
            bpy.data.actions.remove(bpy.data.actions[n])
    # Walk keeps its keys; its hands now follow the forearms. Its wrists have no keys: rest.
