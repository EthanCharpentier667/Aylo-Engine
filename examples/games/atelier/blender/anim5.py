# AwakenTopple, third pass (exec anim.py, anim2.py, anim3.py, anim4.py first). Still on the rod for a long while
# (the game shakes the camera, then dust rises round it); it stirs, struggles a little, tips the stand over with it;
# its feet hit the floor and its weight carries it on, onto its hands and knees; the stand swings back behind it and
# slams down. It catches its breath, gets up on one knee, then to its feet, a step to E3, and looks at itself.

E3 = V((-0.12, -1.22, 0))
# Standing, the arms hang straight (the old 0.66 bent the elbows out): every clip built after this file uses it.
STAND_HAND_L = (0.25, -0.02, 0.6)
STAND_HAND_R = (-0.25, -0.02, 0.6)   # where it stands at the end (the game's rules.awakenOffset: engine (-0.12, 0, 1.22))

# The stand's tilt (degrees forward, about its base's front edge), by frame. Between keys it follows a smooth curve
# (Hermite: each key's slope from its neighbours, flat at a turn), the same the game draws (client/painter.luau): it
# falls faster and faster, stops on the floor, swings back faster and faster and slams.
STAND_TILT3 = [(0, 0), (80, 0), (84, 2), (89, -2), (94, 3), (99, -3), (104, 3), (109, -4), (113, -1), (117, 3),
               (121, 11), (125, 23), (128, 35), (130, 43), (132, 50), (135, 50), (138, 41), (141, 20), (143, -7),
               (146, 3), (149, -1.5), (153, 0)]


def curve_slope(keys, i):
    if i == 0 or i == len(keys) - 1:
        return 0.0
    (t0, a0), (t1, a1), (t2, a2) = keys[i - 1], keys[i], keys[i + 1]
    if (a1 - a0) * (a2 - a1) <= 0:
        return 0.0   # a turn, or held: flat there
    return (a2 - a0) / (t2 - t0)


def curve_at(keys, t):
    if t <= keys[0][0]:
        return keys[0][1]
    for i in range(len(keys) - 1):
        (t0, a0), (t1, a1) = keys[i], keys[i + 1]
        if t <= t1:
            h = t1 - t0
            s = (t - t0) / h
            m0, m1 = curve_slope(keys, i) * h, curve_slope(keys, i + 1) * h
            s2, s3 = s * s, s * s * s
            return (2 * s3 - 3 * s2 + 1) * a0 + (s3 - 2 * s2 + s) * m0 + (-2 * s3 + 3 * s2) * a1 + (s3 - s2) * m1
    return keys[-1][1]


def tilt3(frame):
    return curve_at(STAND_TILT3, frame)


def impacts(action, frames):
    """At these frames the body hits something: it comes in at full speed (no easing into the key)."""
    for fc in iter_fcurves(action):
        for k in fc.keyframe_points:
            if round(k.co.x) in frames:
                k.handle_left_type = 'VECTOR'
        fc.update()


def fix_quats(action):
    """Keep each bone's quaternion keys on one side (q and -q are the same turn, but the keys between them would sweep
    through every other one): flip a key that points away from the one before."""
    groups = {}
    for fc in iter_fcurves(action):
        if fc.data_path.endswith("rotation_quaternion"):
            groups.setdefault(fc.data_path, {})[fc.array_index] = fc
    for path, fcs in groups.items():
        if len(fcs) != 4:
            continue
        n = len(fcs[0].keyframe_points)
        prev = None
        for i in range(n):
            q = [fcs[j].keyframe_points[i].co.y for j in range(4)]
            if prev is not None and sum(a * b for a, b in zip(q, prev)) < 0:
                q = [-x for x in q]
                for j in range(4):
                    k = fcs[j].keyframe_points[i]
                    d = q[j] - k.co.y
                    k.co.y = q[j]
                    k.handle_left.y += d
                    k.handle_right.y += d
            prev = q
        for fc in fcs.values():
            fc.update()


def kneel(frame, root, pelvis, torso, head, hl, hr, fl_w=None, fr_w=None, rfl=(-80, 0, 0),
          rfr=(-80, 0, 0), wl=(0, 0, 0), wr=(0, 0, 0)):
    """A body pose with hands and feet in the world (armature space)."""
    body(frame, root=root, pelvis=pelvis, pelvis_loc=(0, 0, 0), torso=torso, head=head)
    handw(frame, "L", hl, (0, 0, 0), root)
    handw(frame, "R", hr, (0, 0, 0), root)
    footw(frame, "L", fl_w, rfl, root)
    footw(frame, "R", fr_w, rfr, root)
    wrist(frame, "L", wl)
    wrist(frame, "R", wr)
    poles(frame)


def build_awaken_topple3():
    a = new_clip("AwakenTopple", 272, False)
    # Lifeless: nothing moves (the camera closes in, shakes; dust rises round it).
    hang(0)
    hang(46)
    # It stirs: the head comes up, slowly; it looks down at itself; the hands lift a little at its sides.
    hang(58, head=(6, 0, 0))
    hang(66, torso=(0, 0, 0), head=(2, 0, -5))
    hang(76, torso=(6, 0, 0), head=(26, 0, 0), hl=HANG_HL + V((0.02, -0.05, 0.06)), hr=HANG_HR + V((-0.02, -0.05, 0.06)),
         wl=(-10, 0, 0), wr=(-10, 0, 0))
    # It struggles on the tip, a little more each time: the hips roll, the shoulders twist, the hands push at its
    # sides, a foot kicks; the stand wobbles under it.
    for f, s, amp in ((84, 1, 0.6), (89, -1, 0.8), (94, 1, 1.0), (99, -1, 1.0), (104, 1, 1.0)):
        hang(f, root=tipped(H, tilt3(f)) + V((0.015 * s * amp, 0, 0)), pelvis=(0, 0, 5 * s * amp),
             torso=(6, 0, -9 * s * amp), head=(18, 0, 6 * s * amp),
             hl=HANG_HL + V((0.01, -0.05 - 0.02 * s * amp, 0.03 + 0.02 * s * amp)),
             hr=HANG_HR + V((-0.01, -0.05 + 0.02 * s * amp, 0.03 - 0.02 * s * amp)),
             fl=HANG_FL + V((0, -0.08 * max(s, 0) * amp, 0.06 * max(s, 0) * amp)),
             fr=HANG_FR + V((0, -0.08 * max(-s, 0) * amp, 0.06 * max(-s, 0) * amp)),
             wl=(-15, 0, 0), wr=(-15, 0, 0), toes=(30, 0, 0))
    # It gathers itself, leaning back (the stand leans back too)...
    hang(109, root=tipped(H, tilt3(109)), pelvis=(-5, 0, 0), torso=(-10, 0, 0), head=(-4, 0, 0),
         hl=HANG_HL + V((0.02, 0.06, 0.04)), hr=HANG_HR + V((-0.02, 0.06, 0.04)), fl=HANG_FL + V((0, 0.05, 0.03)),
         fr=HANG_FR + V((0, 0.05, 0.03)), wl=(5, 0, 0), wr=(5, 0, 0), toes=(30, 0, 0))
    # ...and throws itself forward: the stand goes over with it, faster and faster, its hands coming up ahead, its
    # feet reaching down; keyed every two frames, on the stand's curve. Its feet hit the floor at 132.
    def mix(u, a, b):
        return tuple(x + (y - x) * u for x, y in zip(a, b))
    for f in list(range(113, 132, 2)) + [132]:
        u = (f - 113) / (132 - 113)
        e = u * u   # it gathers speed
        hands = mix(e, (0.28, -0.42, 0.88), (0.34, -0.64, 1.0))
        on_tilted_rod(f, tilt3(f), mix(e, (-2, 0, 0), (-12, 0, 0)), mix(e, (-2, 0, 0), (-14, 0, 0)), hl=hands,
                      hr=(-hands[0], hands[1], hands[2]), wl=mix(e, (10, 0, 0), (30, 0, 0)),
                      wr=mix(e, (10, 0, 0), (30, 0, 0)), reach=0.07 * e, touch=f == 132)
    at = feet_at(132)
    FL, FR = at["L"], at["R"]
    r = V((0, -1.02, -0.12))
    kneel(134, r, pelvis=(40, 0, 0), torso=(6, 0, 0), head=(-34, 0, 0),
          hl=flat(r, (0.27, -0.5, 0.3)), hr=flat(r, (-0.27, -0.5, 0.3)), fl_w=FL, fr_w=FR,
          rfl=(0, 0, 0), rfr=(0, 0, -8), wl=(40, 0, 0), wr=(40, 0, 0))
    # The hands land (138), then the knees (141): on all fours.
    r = V((0, -1.12, -0.27))
    kneel(138, r, pelvis=(66, 0, 0), torso=(8, 0, 0), head=(-42, 0, 0),
          hl=flat(r, (0.24, -0.6, 0.03)), hr=flat(r, (-0.24, -0.6, 0.03)), fl_w=FL + V((0, 0, 0.02)),
          fr_w=FR + V((0, 0, 0.02)), rfl=(-40, 0, 0), rfr=(-40, 0, 0), wl=(70, 0, 0), wr=(70, 0, 0))
    R4 = V((0, -1.14, -0.38))
    fours = lambda f, root, head, wl=70: kneel(
        f, root, pelvis=(78, 0, 0), torso=(8, 0, 0), head=head,
        hl=V((0.24, R4.y - 0.6, 0.03)), hr=V((-0.24, R4.y - 0.6, 0.03)),
        fl_w=V((0.1, R4.y + 0.36, 0.05)), fr_w=V((-0.1, R4.y + 0.36, 0.05)), wl=(wl, 0, 0), wr=(wl, 0, 0))
    fours(141, R4 + V((0, 0, -0.03)), (-30, 0, 0))
    fours(145, R4, (-26, 0, 0))
    # The stand slams down behind it (144): it starts, looks back under its arm; then catches its breath, head down.
    fours(150, R4 + V((0, 0, 0.01)), (-24, 0, -40))
    fours(158, R4 + V((0, 0, 0.01)), (-22, 0, -44))
    fours(166, R4 + V((0, 0, -0.01)), (-40, 0, 0))
    fours(174, R4, (-30, 0, 0))
    # It sits back up on its knees, hands on its thighs...
    rk = V((0, R4.y + 0.12, -0.36))
    kneel(184, rk, pelvis=(14, 0, 0), torso=(6, 0, 0), head=(10, 0, 0),
          hl=flat(rk, (0.2, -0.22, 0.42)), hr=flat(rk, (-0.2, -0.22, 0.42)),
          fl_w=V((0.1, R4.y + 0.36, 0.05)), fr_w=V((-0.1, R4.y + 0.36, 0.05)), wl=(-10, 0, 0), wr=(-10, 0, 0))
    # ...brings its right foot forward, a hand on that knee, the other on the floor...
    fr_k = V((-0.13, R4.y - 0.12, FOOT_R.z))
    rk2 = V((-0.03, R4.y + 0.06, -0.3))
    kneel(194, rk2, pelvis=(24, 0, 0), torso=(14, 0, 0), head=(0, 0, 0),
          hl=flat(rk2, (0.22, -0.3, 0.3)), hr=flat(rk2, (-0.14, -0.3, 0.46)),
          fl_w=V((0.1, R4.y + 0.36, 0.05)), fr_w=fr_k, rfr=(0, 0, -8), wl=(-10, 0, 0), wr=(-30, 0, 0))
    # ...and pushes up to its feet, the left foot coming under it.
    fl_u = V((0.1, R4.y + 0.08, FOOT_L.z))
    ru = V((-0.02, R4.y - 0.02, -0.12))
    kneel(204, ru, pelvis=(22, 0, 0), torso=(10, 0, 0), head=(-4, 0, 0),
          hl=flat(ru, (0.22, -0.24, 0.5)), hr=flat(ru, (-0.2, -0.3, 0.5)),
          fl_w=(fl_u + V((0.1, R4.y + 0.36, 0.05))) / 2 + V((0, 0, 0.08)), fr_w=fr_k, rfl=(-20, 0, 0), rfr=(0, 0, -8))
    pose_(212, root=V((-0.04, R4.y - 0.06, -0.02)), pelvis=(6, 0, 0), torso=(4, 0, 0), head=(0, 0, 0),
          hl=(0.26, -0.1, 0.64), hr=(-0.26, -0.1, 0.64), fl=fl_u, fr=fr_k, feet_world=True)
    # On its feet: it looks back over its right shoulder at the stand, then steps to its place.
    pose_(220, root=V((-0.05, R4.y - 0.06, -0.015)), pelvis=(0, 0, -8), torso=(0, 0, -18), head=(-4, 0, -50),
          fl=fl_u, fr=fr_k, feet_world=True)
    fl_e, fr_e = world(FOOT_LOCAL_L, E3, 0), world(FOOT_LOCAL_R, E3, 0)
    pose_(228, root=(V((-0.05, R4.y - 0.06, 0)) + E3) / 2 + V((0, 0, -0.01)), pelvis=(0, 0, -4), torso=(2, 0, -6),
          head=(0, 0, -10), fl=fl_u, fr=(fr_k + fr_e) / 2 + V((0, 0, 0.07)), feet_world=True)
    pose_(234, root=E3 + V((0.01, 0, -0.01)), torso=(2, 0, 0), head=(0, 0, 0), fl=(fl_u + fl_e) / 2 + V((0, 0, 0.06)),
          fr=fr_e, feet_world=True)
    observe_at(238)
    finish(a)
    impacts(a, {132, 138, 141})


def observe_at(f0):
    """observe() of anim4, at E3. Ends at f0 + 34 (a shorter look: hands, itself, the brushes)."""
    E = E3
    fl, fr = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)
    pose_(f0, root=E, fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 10, root=E, torso=(6, 0, 0), head=(26, 0, 0), hl=(0.16, -0.34, 1.05), hr=(-0.16, -0.34, 1.05),
          fl=fl, fr=fr, feet_world=True)
    pose_(f0 + 18, root=E, torso=(6, 0, 0), head=(24, 0, 4), hl=(0.18, -0.33, 1.07), hr=(-0.15, -0.35, 1.03),
          fl=fl, fr=fr, feet_world=True, wl=(0, 80, 0), wr=(0, -80, 0))
    pose_(f0 + 25, root=E, torso=(10, 0, 0), head=(36, 0, 0), fl=fl, fr=fr, feet_world=True)
    # It looks to its left at the brushes, the way PickUp turns: PickUp starts from this pose.
    pose_(f0 + 34, root=E, torso=(6, 0, 10), head=(30, 0, 30), fl=fl, fr=fr, feet_world=True)


def feet_at(frame):
    """Where the feet are (armature space) at `frame` of the current clip."""
    bpy.context.scene.frame_set(frame)
    bpy.context.view_layer.update()
    out = {}
    for s in ("L", "R"):
        out[s] = pose.bones["IK_Foot." + s].head.copy()
    return out


def build_v5():
    """The new AwakenTopple, and PickUp from where it now leaves the body."""
    global AWAKE_E
    build_awaken_topple3()
    AWAKE_E = E3
    build_pick_up3()
    for action in bpy.data.actions:
        fix_quats(action)
