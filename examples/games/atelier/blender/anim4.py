# Three ways off the stand, to choose from (exec anim.py, anim2.py, anim3.py first). Each is a clip that starts hung
# on the rod, wakes, gets off its own way, and ends standing at AWAKE_E (where PickUp starts), looking at its hands:
#   AwakenStep   - feet on the base, it rises on tiptoe off the rod's tip, steps down, teeters, finds its balance.
#   AwakenKnee   - the same, but it misses the step down: a knee and a hand on the floor, then up.
#   AwakenTopple - it struggles, the stand tips forward with it until its feet touch the floor; it pulls itself off
#                  and the stand rocks back behind it (the game tips the stand: STAND_TILT below).
from mathutils import Matrix

PIVOT = V((0, -0.233, 0))   # the base's front edge: the stand tips about it


def wake():
    """Frames 0-56: lifeless, twitches, a breath, it looks down at itself, takes the rod."""
    hang(0)
    hang(8, pelvis=(0, 0, 1.0), head=(15, 0, 2))
    hang(12, hr=HANG_HR + V((-0.02, -0.05, 0.12)), wr=(-30, 0, 0))
    hang(16)
    hang(20, hl=HANG_HL + V((0.02, -0.05, 0.12)), wl=(-30, 0, 0), head=(12, 0, -3))
    hang(24)
    hang(32, torso=(-4, 0, 0), head=(4, 0, 0))
    hang(42, torso=(0, 0, 0), head=(-4, 0, 0), toes=(30, 0, 0))
    hang(50, torso=(8, 0, 0), head=(32, 0, 0), toes=(30, 0, 0))
    hang(56, torso=(6, 0, 0), head=(20, 0, 0), hl=V((0.34, -0.08, 0.7)), hr=V((-0.34, -0.08, 0.7)), wl=(-10, 0, 0),
         wr=(-10, 0, 0))


def observe(f0):
    """From f0, standing at AWAKE_E: looks at its hands, turns them, looks down at itself, at the room, at the
    brushes. Ends at f0 + 54."""
    E = AWAKE_E
    fl, fr = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)
    pose_(f0, root=E, fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 12, root=E, torso=(6, 0, 0), head=(26, 0, 0), hl=(0.16, -0.34, 1.05), hr=(-0.16, -0.34, 1.05),
          fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 22, root=E, torso=(6, 0, 0), head=(24, 0, 4), hl=(0.18, -0.33, 1.07), hr=(-0.15, -0.35, 1.03),
          fl=fl, fr=fr, feet_world=True, wl=(0, 80, 0), wr=(0, -80, 0))
    pose_(f0 + 30, root=E, torso=(10, 0, 0), head=(36, 0, 0), fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 40, root=E, torso=(0, 0, 14), head=(-4, 0, 34), fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 54, root=E, torso=(6, 0, 10), head=(30, 0, 30), fl=fl, fr=fr, feet_world=True)


BASE_FL = V((0.08, -0.06, FOOT_L.z + BASE_TOP))   # feet flat on the base
BASE_FR = V((-0.08, -0.04, FOOT_R.z + BASE_TOP))


def off_the_tip():
    """56-90: feet down on the base, up on tiptoe, the pelvis over the rod's tip and forward off it, down on the base's
    front."""
    pose_(66, root=H, pelvis_loc=(0, 0, 0), torso=(10, 0, 0), head=(26, 0, 0), hl=V((0.6, -0.1, 0.9)), hr=V((-0.6, -0.1, 0.9)),
          fl=BASE_FL, fr=BASE_FR, feet_world=True, wl=(-40, 0, 0), wr=(-40, 0, 0))
    up = 0.11
    pose_(76, root=H + V((0, 0.01, up)), pelvis_loc=(0, 0, 0), torso=(16, 0, 0), head=(20, 0, 0),
          hl=V((0.76, -0.1, 1.12)), hr=V((-0.76, -0.1, 1.12)), fl=BASE_FL + V((0, 0.03, 0.08)),
          fr=BASE_FR + V((0, 0.03, 0.08)), feet_world=True, rfl=(-35, 0, 0), rfr=(-35, 0, 0), wl=(-60, 0, 0),
          wr=(-60, 0, 0))
    pose_(84, root=H + V((0, -0.1, up - 0.01)), pelvis_loc=(0, 0, 0), torso=(12, 0, 0), head=(10, 0, 0),
          hl=(0.6, -0.4, 1.12), hr=(-0.6, -0.4, 1.12), fl=BASE_FL + V((0, -0.02, 0.08)), fr=BASE_FR + V((0, -0.02, 0.08)),
          feet_world=True, rfl=(-35, 0, 0), rfr=(-35, 0, 0))
    root = V((0, -0.12, BASE_TOP - 0.03))
    pose_(90, root=root, pelvis=(6, 0, 0), torso=(8, 0, 0), head=(6, 0, 0), hl=(0.3, -0.1, 0.72), hr=(-0.3, -0.1, 0.72),
          fl=V((0.08, -0.14, FOOT_L.z + BASE_TOP)), fr=V((-0.08, -0.12, FOOT_R.z + BASE_TOP)), feet_world=True)


def build_awaken_step():
    """Off the tip, it steps down off the base, teeters a step, two, arms out, and finds its balance at AWAKE_E."""
    a = new_clip("AwakenStep", 196, False)
    wake(); off_the_tip()
    fl0 = V((0.08, -0.14, FOOT_L.z + BASE_TOP))
    # The right foot down to the floor ahead.
    fr1 = V((-0.3, -0.45, FOOT_R.z))
    pose_(96, root=V((-0.04, -0.22, 0.07)), pelvis=(8, 0, -4), torso=(8, 0, 4), head=(14, 0, 0), hl=(0.38, -0.12, 0.85),
          hr=(-0.35, -0.12, 0.8), fl=fl0, fr=(fr1 + fl0) / 2 + V((0, 0, 0.06)), feet_world=True)
    pose_(102, root=V((-0.08, -0.36, -0.03)), pelvis=(10, 0, -6), torso=(10, 0, 6), head=(10, 0, 0),
          hl=(0.78, -0.2, 1.05), hr=(-0.78, -0.15, 1.0), fl=fl0 + V((0, 0, 0.03)), fr=fr1, feet_world=True, rfl=(30, 0, 0))
    # The left foot follows, past it: it teeters forward, arms out.
    fl1 = V((-0.14, -0.7, FOOT_L.z))
    pose_(108, root=V((-0.13, -0.55, 0.0)), pelvis=(8, 0, 4), torso=(12, 0, -4), head=(0, 0, 0), hl=(0.78, -0.25, 1.15),
          hr=(-0.78, -0.2, 1.1), fl=(fl0 + fl1) / 2 + V((0, 0, 0.08)), fr=fr1, feet_world=True)
    pose_(114, root=V((-0.2, -0.72, -0.04)), pelvis=(10, 0, 6), torso=(14, 0, -8), head=(-6, 0, -4),
          hl=(0.78, -0.3, 1.2), hr=(-0.78, -0.25, 1.12), fl=fl1, fr=fr1 + V((0, 0, 0.02)), feet_world=True, rfr=(30, 0, 0))
    # A last step with the right foot to stand, then it sways, arms out, and settles.
    E = AWAKE_E
    fl_e, fr_e = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)
    pose_(120, root=(E + V((0.06, 0.06, 0)) * 1), pelvis=(4, 0, 0), torso=(6, 0, 4), head=(0, 0, 2), hl=(0.78, -0.15, 1.1),
          hr=(-0.78, -0.15, 1.15), fl=fl1, fr=(fr1 + fr_e) / 2 + V((0, 0, 0.08)), feet_world=True)
    pose_(126, root=E + V((0, 0, -0.03)), pelvis=(2, 0, -4), torso=(-2, 0, 6), head=(0, 0, -6), hl=(0.78, -0.05, 1.14),
          hr=(-0.78, -0.05, 1.1), fl=fl_e, fr=fr_e, feet_world=True)
    pose_(134, root=E + V((0.01, 0, -0.02)), torso=(0, 0, -5), pelvis=(0, 0, 3), head=(0, 0, 4), hl=(0.78, -0.04, 1.0),
          hr=(-0.48, -0.04, 0.88), fl=fl_e, fr=fr_e, feet_world=True)
    observe(142)
    finish(a)


def build_awaken_knee():
    """It misses the step down: lands on the right foot too far, a left knee and the right hand go to the floor; a
    breath, a hand on its knee, up."""
    a = new_clip("AwakenKnee", 240, False)
    wake(); off_the_tip()
    fl0 = V((0.08, -0.14, FOOT_L.z + BASE_TOP))
    fr1 = V((-0.28, -0.55, FOOT_R.z))
    pose_(96, root=V((-0.05, -0.25, 0.05)), pelvis=(14, 0, -4), torso=(14, 0, 4), head=(0, 0, 0), hl=(0.45, -0.2, 0.9),
          hr=(-0.4, -0.2, 0.85), fl=fl0, fr=(fr1 + fl0) / 2 + V((0, 0, 0.04)), feet_world=True)
    # Too far: the right foot lands, the body goes on, the left knee comes down.
    pose_(101, root=V((-0.12, -0.45, -0.14)), pelvis=(26, 0, -8), torso=(22, 0, 6), head=(-14, 0, 0),
          hl=(0.55, -0.4, 0.8), hr=(-0.4, -0.6, 0.6), fl=fl0 + V((0, -0.1, 0.02)), fr=fr1, feet_world=True, rfl=(50, 0, 0))
    knee_root = V((-0.22, -0.62, -0.38))
    fl_k = V((-0.08, -0.25, 0.06))   # the left shin on the floor, the knee under the hip
    pose_(106, root=knee_root, pelvis=(20, 0, -6), torso=(30, 0, 8), head=(-20, 0, 0), hl=(0.2, -0.4, 0.45),
          hr=(-0.42, -1.05, 0.04), hands_world=False, fl=fl_k, fr=fr1 + V((0, -0.08, 0)), feet_world=True,
          rfl=(-80, 0, 0), wl=(-20, 0, 0), wr=(70, 0, 0))
    pose_(110, root=knee_root + V((0, 0, -0.02)), pelvis=(22, 0, -6), torso=(34, 0, 8), head=(-26, 0, 0),
          hl=(0.22, -0.4, 0.42), hr=(-0.42, -1.05, 0.04), fl=fl_k, fr=fr1 + V((0, -0.08, 0)), feet_world=True,
          rfl=(-80, 0, 0), wl=(-20, 0, 0), wr=(70, 0, 0))
    # A breath down there, the head hung; then a hand on its knee and up.
    for f, br in ((122, 1), (134, 0), (146, 1)):
        pose_(f, root=knee_root + V((0, 0, -0.01 * br)), pelvis=(20, 0, -6), torso=(30 + 3 * br, 0, 8),
              head=(-30 - 6 * br, 0, 0), hl=(0.2, -0.42, 0.44), hr=(-0.42, -1.05, 0.04), fl=fl_k,
              fr=fr1 + V((0, -0.08, 0)), feet_world=True, rfl=(-80, 0, 0), wl=(-20, 0, 0), wr=(70, 0, 0))
    pose_(154, root=knee_root + V((0, -0.04, 0.02)), pelvis=(18, 0, -4), torso=(22, 0, 4), head=(-6, 0, 0),
          hl=(0.3, -0.12, 0.5), hr=(-0.28, -0.42, 0.5), fl=fl_k, fr=fr1 + V((0, -0.08, 0)), feet_world=True,
          rfl=(-80, 0, 0), wl=(-30, 0, 0), wr=(-30, 0, 0))
    E = AWAKE_E
    fl_e, fr_e = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)
    pose_(166, root=E + V((0.08, 0.12, -0.2)), pelvis=(24, 0, 0), torso=(16, 0, 0), head=(-4, 0, 0),
          hl=(0.32, -0.18, 0.56), hr=(-0.32, -0.3, 0.56), fl=(fl_k + fl_e) / 2 + V((0, 0, 0.06)), fr=fr1 + V((0, -0.08, 0)),
          feet_world=True)
    pose_(178, root=E + V((0, 0, -0.04)), pelvis=(4, 0, 0), torso=(4, 0, 0), head=(0, 0, 0), hl=(0.34, -0.06, 0.74),
          hr=(-0.34, -0.06, 0.74), fl=fl_e, fr=(fr1 + fr_e) / 2 + V((0, 0, 0.04)), feet_world=True)
    observe(186)
    finish(a)


def tipped(point, angle):
    """A point of the stand's rod, the stand tipped forward by `angle` degrees about the base's front edge."""
    return PIVOT + Matrix.Rotation(math.radians(angle), 3, 'X') @ (V(point) - PIVOT)


# How far the stand is tipped, by frame of AwakenTopple: the game tips its stand the same (degrees, forward).
STAND_TILT = [(0, 0), (60, 0), (64, 3), (68, -2), (72, 4), (78, -2), (84, 8), (92, 22), (100, 38), (106, 48),
              (112, 50), (118, 46), (124, 20), (128, -6), (133, 4), (138, -2), (144, 0)]


def build_awaken_topple():
    """It struggles; the stand tips forward with it until its feet touch the floor; it pulls itself off the tip and
    the stand rocks back behind it; it steps forward to AWAKE_E."""
    a = new_clip("AwakenTopple", 214, False)
    wake()
    jerks = [(62, 0.03, (8, 0, -16), (0, 0, 8)), (68, -0.03, (10, 0, 16), (0, 0, -8)), (72, 0.02, (8, 0, -12), (0, 0, 6)),
             (78, -0.02, (10, 0, 12), (0, 0, -6))]
    for f, dx, torso, pelvis in jerks:
        hang(f, root=H + V((dx, 0, 0)), torso=torso, pelvis=pelvis, head=(torso[0] + 10, 0, -torso[2] * 0.5),
             hl=V((0.62, -0.2 - 0.1 * (dx > 0 and 1 or 0), 0.95 + 4 * dx)), hr=V((-0.62, -0.2 - 0.1 * (dx < 0 and 1 or 0), 0.95 - 4 * dx)),
             fl=HANG_FL + V((0, -0.1, 0.1)), fr=HANG_FR + V((0, 0.05, 0)), wl=(-10, 0, 0), wr=(-10, 0, 0))
    # It throws itself forward: the stand goes with it, its body on the tipping rod, legs reaching for the floor.
    tilt = dict(STAND_TILT)
    for f in (84, 92, 100, 106, 112):
        ang = tilt[f]
        root = tipped(H, ang)
        lean = ang  # the pelvis turns with the rod
        fl = V((0.1, -0.62 - 0.004 * ang, FOOT_L.z + max(0, 0.25 - ang * 0.006)))
        fr = V((-0.1, -0.58 - 0.004 * ang, FOOT_R.z + max(0, 0.25 - ang * 0.006)))
        key(f, "Root", loc=root, rot=(lean, 0, 0))
        key(f, "Pelvis", loc=(0, 0, 0), rot=(0, 0, 0))
        key(f, "Torso", rot=(-min(lean * 0.7, 32), 0, 0))
        key(f, "Head", rot=(-min(lean * 0.3, 14), 0, 0))
        # The arms reach forward and out, for the floor coming up.
        hand(f, "L", V((0.5, -0.5, 1.05)), (0, 0, 0)); hand(f, "R", V((-0.5, -0.5, 1.05)), (0, 0, 0))
        wrist(f, "L", (20, 0, 0)); wrist(f, "R", (20, 0, 0))
        for side, at in (("L", fl), ("R", fr)):
            rest = FOOT_L if side == "L" else FOOT_R
            loc = Matrix.Rotation(math.radians(-lean), 3, 'X') @ (at - root)
            key(f, "IK_Foot." + side, loc=loc - rest, rot=(-lean, 0, 0))
        poles(f)
    # Feet on the floor: it pushes itself up off the tip and forward (118), the stand swings back behind it.
    feet_l, feet_r = V((0.1, -0.86, FOOT_L.z)), V((-0.1, -0.82, FOOT_R.z))
    pose_(118, root=V((0, -0.62, 0.02)), pelvis=(10, 0, 0), torso=(4, 0, 0), head=(4, 0, 0), hl=(0.4, -0.1, 0.8),
          hr=(-0.4, -0.1, 0.8), fl=feet_l, fr=feet_r, feet_world=True)
    pose_(124, root=V((-0.06, -0.72, -0.04)), pelvis=(12, 0, -4), torso=(8, 0, 6), head=(8, 0, -10), hl=(0.78, -0.2, 1.1),
          hr=(-0.78, -0.15, 1.08), fl=feet_l, fr=feet_r, feet_world=True)
    # It looks back at the rocking stand, then steps to AWAKE_E.
    pose_(132, root=V((-0.06, -0.74, -0.03)), pelvis=(4, 0, -10), torso=(0, 0, -24), head=(-4, 0, -50),
          hl=(0.4, -0.05, 0.8), hr=(-0.4, -0.05, 0.8), fl=feet_l, fr=feet_r, feet_world=True)
    E = AWAKE_E
    fl_e, fr_e = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)
    pose_(146, root=V((-0.06, -0.74, -0.015)), torso=(0, 0, -20), head=(0, 0, -44), fl=feet_l, fr=feet_r,
          feet_world=True)
    pose_(152, root=(V((-0.06, -0.74, 0)) + E) / 2, torso=(2, 0, -6), head=(0, 0, -10), fl=feet_l,
          fr=(feet_r + fr_e) / 2 + V((0, 0, 0.08)), feet_world=True)
    pose_(158, root=E + V((0.03, 0.03, 0)), torso=(2, 0, 0), head=(0, 0, 0), fl=(feet_l + fl_e) / 2 + V((0, 0, 0.08)),
          fr=fr_e, feet_world=True)
    observe(160)
    finish(a)


def build_exits():
    build_awaken_step(); build_awaken_knee(); build_awaken_topple()


# --- AwakenTopple, second pass ----------------------------------------------------------------------------------------

# The stand's tilt (degrees forward, about the base's front edge), by frame: wobbles while it struggles, leans back as
# it gathers itself, then goes over with it; let go, it swings back past upright, slams down and settles.
STAND_TILT2 = [(0, 0), (58, 0), (62, 3), (66, -2), (70, 4), (74, -3), (78, 2), (82, -4), (86, 6), (92, 20), (99, 36),
               (105, 46), (110, 50), (115, 49), (119, 40), (123, 18), (127, -7), (131, 4), (135, -2), (140, 0)]


def tilt_at(frame):
    for (f0, a0), (f1, a1) in zip(STAND_TILT2, STAND_TILT2[1:]):
        if frame <= f1:
            t = (frame - f0) / (f1 - f0)
            t = t * t * (3 - 2 * t)
            return a0 + (a1 - a0) * t
    return STAND_TILT2[-1][1]


def on_tilted_rod(f, ang, torso, head, hl, hr, wl=(0, 0, 0), wr=(0, 0, 0), reach=0.0, touch=False, spread=0.1):
    """Its pelvis on the tip of the tipped rod, the body turned with it. The torso and head straighten up against it
    (given in the body's axes); the feet hang under the pelvis, toes down, reaching `reach` ahead for the floor, flat
    on it once `touch`."""
    root = tipped(H, ang)
    pelvis = root + Matrix.Rotation(math.radians(ang), 3, 'X') @ V((0, 0, 0.794))
    key(f, "Root", loc=root, rot=(ang, 0, 0))
    key(f, "Pelvis", loc=(0, 0, 0), rot=(0, 0, 0))
    key(f, "Torso", rot=torso)
    key(f, "Head", rot=head)
    hand(f, "L", V(hl), (0, 0, 0)); hand(f, "R", V(hr), (0, 0, 0))
    wrist(f, "L", wl); wrist(f, "R", wr)
    z = FOOT_L.z if touch else max(FOOT_L.z, pelvis.z - 0.66)
    toes = 0 if touch else 35
    for side, dx, lift in (("L", spread, 0.0), ("R", -spread, 0.02)):
        at = V((dx, pelvis.y - reach, z + (0 if touch else lift)))
        rest = FOOT_L if side == "L" else FOOT_R
        loc = Matrix.Rotation(math.radians(-ang), 3, 'X') @ (at - root)
        key(f, "IK_Foot." + side, loc=loc - rest, rot=(toes - ang, 0, 0))
    poles(f)


def build_awaken_topple2():
    a = new_clip("AwakenTopple", 214, False)
    wake()
    # It struggles: sways one way, then the other, the arms swinging, a leg kicking; the stand wobbles under it.
    sway = [(62, 0.03, 1), (66, -0.03, -1), (70, 0.035, 1), (74, -0.035, -1), (78, 0.02, 1)]
    for f, dx, s in sway:
        ang = tilt_at(f)
        hang(f, root=tipped(H, ang) + V((dx, 0, 0)), pelvis=(0, 0, 6 * s), torso=(6, 0, -14 * s), head=(14, 0, 8 * s),
             hl=V((0.6, -0.1 - 0.15 * s, 0.9 + 0.08 * s)), hr=V((-0.6, -0.1 + 0.15 * s, 0.9 - 0.08 * s)),
             fl=HANG_FL + V((0, -0.12 * max(s, 0), 0.1 * max(s, 0))), fr=HANG_FR + V((0, -0.12 * max(-s, 0), 0.1 * max(-s, 0))),
             wl=(-10, 0, 0), wr=(-10, 0, 0), toes=(30, 0, 0))
    # It gathers itself: leans back, arms back (the stand leans back too)...
    hang(82, root=tipped(H, tilt_at(82)), pelvis=(-6, 0, 0), torso=(-14, 0, 0), head=(-6, 0, 0),
         hl=V((0.45, 0.25, 0.85)), hr=V((-0.45, 0.25, 0.85)), fl=HANG_FL + V((0, 0.06, 0.04)), fr=HANG_FR + V((0, 0.06, 0.04)),
         wl=(10, 0, 0), wr=(10, 0, 0), toes=(30, 0, 0))
    # ...and throws itself forward: the stand goes over with it, the body falling with it, its arms reaching out ahead
    # and its feet for the floor.
    for f, torso, head, reach in ((86, (-2, 0, 0), (-2, 0, 0), 0.0), (92, (-7, 0, 0), (-6, 0, 0), 0.04),
                                  (99, (-12, 0, 0), (-10, 0, 0), 0.06), (105, (-16, 0, 0), (-12, 0, 0), 0.08)):
        on_tilted_rod(f, tilt_at(f), torso, head, hl=(0.34, -0.62, 1.04), hr=(-0.34, -0.62, 1.04), wl=(25, 0, 0),
                      wr=(25, 0, 0), reach=reach)
    # Its feet on the floor (110): the body still on the tip, it pushes its chest up off the fall.
    on_tilted_rod(110, tilt_at(110), (-18, 0, 0), (-14, 0, 0), hl=(0.4, -0.56, 0.98), hr=(-0.4, -0.56, 0.98),
                  wl=(25, 0, 0), wr=(25, 0, 0), reach=0.07, touch=True)
    on_tilted_rod(115, tilt_at(115), (-22, 0, 0), (-12, 0, 0), hl=(0.46, -0.46, 0.95), hr=(-0.46, -0.46, 0.95),
                  wl=(15, 0, 0), wr=(15, 0, 0), reach=0.07, touch=True)
    # It straightens over its feet: the rod slides out of it, ahead, and the stand, let go, swings back.
    feet_l, feet_r = V((0.1, -0.85, FOOT_L.z)), V((-0.1, -0.85, FOOT_R.z))
    pose_(120, root=V((0, -0.84, -0.03)), pelvis=(10, 0, 0), torso=(8, 0, 0), head=(4, 0, 0), hl=(0.52, -0.42, 0.92),
          hr=(-0.52, -0.42, 0.92), fl=feet_l, fr=feet_r, feet_world=True)
    # Carried on by it: a step forward and to the right, arms wide.
    fr1 = V((-0.32, -1.04, FOOT_R.z))
    pose_(123, root=V((-0.06, -0.92, -0.03)), pelvis=(12, 0, -4), torso=(10, 0, 6), head=(6, 0, 0), hl=(0.56, -0.34, 0.9),
          hr=(-0.58, -0.38, 0.94), fl=feet_l, fr=(feet_r + fr1) / 2 + V((0, 0, 0.1)), feet_world=True, rfr=(10, 0, -8))
    pose_(126, root=V((-0.15, -0.98, -0.05)), pelvis=(8, 0, -6), torso=(6, 0, 4), head=(10, 0, 0), hl=(0.5, -0.26, 0.84),
          hr=(-0.54, -0.3, 0.88), fl=feet_l + V((0, 0, 0.02)), fr=fr1, feet_world=True, rfl=(25, 0, 0))
    # The stand slams down behind it (127): it turns, startled, and looks back at it over its right shoulder.
    pose_(131, root=V((-0.17, -0.97, -0.02)), pelvis=(0, 0, -12), torso=(0, 0, -22), head=(-6, 0, -58),
          hl=(0.5, -0.1, 0.88), hr=(-0.55, 0.0, 0.9), fl=feet_l, fr=fr1, feet_world=True)
    pose_(142, root=V((-0.17, -0.97, -0.015)), pelvis=(0, 0, -10), torso=(-2, 0, -20), head=(-4, 0, -54),
          hl=(0.32, -0.04, 0.72), hr=(-0.34, 0.0, 0.72), fl=feet_l, fr=fr1, feet_world=True)
    # It turns back ahead and steps to its place: the left foot, then the right.
    E = AWAKE_E
    fl_e, fr_e = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)
    pose_(147, root=V((-0.22, -0.95, -0.01)), pelvis=(0, 0, -4), torso=(2, 0, -8), head=(2, 0, -14),
          fl=(feet_l + fl_e) / 2 + V((0, 0, 0.08)), fr=fr1, feet_world=True)
    pose_(151, root=V((-0.28, -0.92, -0.015)), torso=(2, 0, -2), head=(0, 0, -4), fl=fl_e, fr=fr1, feet_world=True)
    pose_(155, root=E + V((0.02, 0, -0.01)), torso=(2, 0, 0), head=(0, 0, 0), fl=fl_e,
          fr=(fr1 + fr_e) / 2 + V((0, 0, 0.07)), feet_world=True)
    observe(160)
    finish(a)


def observe(f0):
    """From f0, standing at AWAKE_E: a breath; it lifts its hands and looks at them, turns them; looks down at itself;
    a long look at the room, turning; then at the brushes lying ahead. Ends at f0 + 54."""
    E = AWAKE_E
    fl, fr = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)
    pose_(f0, root=E, torso=(2, 0, 0), head=(0, 0, 0), fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 8, root=E, torso=(4, 0, 0), head=(18, 0, 0), hl=(0.26, -0.22, 0.86), hr=(-0.26, -0.22, 0.86),
          fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 16, root=E, torso=(6, 0, 0), head=(26, 0, 2), hl=(0.2, -0.34, 1.04), hr=(-0.22, -0.32, 1.0),
          fl=fl, fr=fr, feet_world=True, wl=(10, 0, 0), wr=(10, 0, 0))
    pose_(f0 + 24, root=E, torso=(6, 0, 0), head=(24, 0, -4), hl=(0.22, -0.33, 1.06), hr=(-0.2, -0.34, 1.02),
          fl=fl, fr=fr, feet_world=True, wl=(0, 70, 0), wr=(0, -70, 0))
    pose_(f0 + 32, root=E, torso=(10, 0, 0), head=(34, 0, 0), fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 42, root=E, pelvis=(0, 0, 4), torso=(0, 0, 14), head=(-4, 0, 30), fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 54, root=E, torso=(6, 0, 10), head=(28, 0, 28), fl=fl, fr=fr, feet_world=True)


def build_exits2():
    build_awaken_topple2()
