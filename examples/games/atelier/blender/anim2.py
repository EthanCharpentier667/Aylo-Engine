# The mannequin's long clips, on top of anim.py's helpers (exec anim.py first): Awaken, the cutscene from the stand to
# its feet; PickUp, the brushes from the floor to its back; Draw*, a brush from the back to the hand; Sheathe*, back.
# Places are in the armature's space (front -Y, left +X, Z up), absolute: the helpers below take the Root's offset
# out, since the IK targets are children of Root.

AWAKE_END = V((0, -1.0, 0))      # where Awaken leaves the body: the game moves the entity 1 m forward

# The brushes on the floor in front of where Awaken ends, lying along the front, handles toward the mannequin: where
# the hands take them (armature space, from the body's place after Awaken).
GRIP_L = V((0.42, -0.42, 0.07))
GRIP_R = V((-0.42, -0.42, 0.07))
# Behind the hips, where a brush's handle rests on the back.
HIP_L = V((0.3, 0.15, 0.74))
HIP_R = V((-0.3, 0.15, 0.74))


def flat(root, offset):
    """A place `offset` from the body across the floor, at the absolute height offset[2]."""
    return V((root[0] + offset[0], root[1] + offset[1], offset[2]))


def handw(frame, side, at, rot, root):
    hand(frame, side, V(at) - V(root), rot)


def footw(frame, side, at, rot, root):
    rest = FOOT_L if side == "L" else FOOT_R
    key(frame, "IK_Foot." + side, loc=V(at) - V(root) - rest, rot=rot)


def standing(frame, root, head=(-2, 0, 0), torso=(2, 0, 0), pelvis=(0, 0, 0), hl=None, hr=None, rl=DOWN_L, rr=DOWN_R,
             pelvis_loc=(0, 0, -0.015)):
    """Feet planted under the body at `root`; hands at absolute places relative to the body (default: hanging)."""
    body(frame, root=root, pelvis_loc=pelvis_loc, pelvis=pelvis, torso=torso, head=head)
    handw(frame, "L", V(root) + V(hl if hl else STAND_HAND_L), rl, root)
    handw(frame, "R", V(root) + V(hr if hr else STAND_HAND_R), rr, root)
    footw(frame, "L", V(root) + FOOT_L + V((0.02, 0, 0)), (0, 0, 0), root)
    footw(frame, "R", V(root) + FOOT_R + V((-0.02, 0.03, 0)), (0, 0, -8), root)
    poles(frame)


def hanging(frame, head=(14, 0, 0), torso=(4, 0, 0), pelvis=(0, 0, 0), hl=(0.19, -0.03, 0.6), hr=(-0.19, -0.03, 0.6),
            rl=DOWN_L, rr=DOWN_R, feet=(0.04, 0.03), toes=40):
    """On the rod: the body lifted by HANG, the feet hanging over the base."""
    root = (0, 0, HANG)
    body(frame, root=root, pelvis=pelvis, torso=torso, head=head)
    hand(frame, "L", hl, rl)
    hand(frame, "R", hr, rr)
    foot(frame, "L", FOOT_L + V((0.01, feet[0], feet[1])), (toes, 0, 0))
    foot(frame, "R", FOOT_R + V((-0.01, feet[0], feet[1])), (toes, 0, 0))
    poles(frame)


def all_fours(frame, root, head=(-45, 0, 0), torso=(8, 0, 0), breathe=0.0, shake=0.0):
    """On hands and knees: the pelvis over the knees, the back near level, the hands under the shoulders."""
    body(frame, root=root, pelvis=(78, 0, 0), pelvis_loc=(0, 0, -0.01 * breathe), torso=(torso[0] + 3 * breathe, 0, 0),
         head=(head[0], 0, shake))
    r = V(root)
    handw(frame, "L", flat(root, (0.23, -0.6, 0.03)), (0, 0, -90), root)
    handw(frame, "R", flat(root, (-0.23, -0.6, 0.03)), (0, 0, 90), root)
    footw(frame, "L", flat(root, (0.1, 0.36, 0.05)), (-80, 0, 0), root)
    footw(frame, "R", flat(root, (-0.1, 0.36, 0.05)), (-80, 0, 0), root)
    poles(frame)


def build_awaken():
    a = new_clip("Awaken", 440, False)
    E = AWAKE_END
    # Lifeless on the rod, swaying a little.
    hanging(0)
    hanging(20, pelvis=(0, 0, 1.2), head=(15, 0, 2))
    hanging(40)
    # A twitch: the right hand jerks, then the left.
    hanging(48, hr=(-0.21, -0.07, 0.75), rr=(0, -60, 0))
    hanging(52)
    hanging(58, hl=(0.22, -0.06, 0.74), rl=(0, 62, 0), head=(12, 0, -3))
    hanging(62)
    # A first breath: the chest lifts, the head jolts up a little and falls back.
    hanging(70, torso=(-4, 0, 0), head=(6, 0, 0))
    hanging(80, torso=(1, 0, 0), head=(12, 0, 0))
    # It lifts its head, slowly, and looks ahead.
    hanging(100, torso=(0, 0, 0), head=(-2, 0, 0), toes=30)
    # It looks down at itself, then lifts its left hand to its face and turns it.
    hanging(112, torso=(6, 0, 0), head=(32, 0, 0), toes=30)
    hanging(128, torso=(4, 0, 0), head=(20, 0, -6), hl=(0.05, -0.24, 1.4), rl=FRONT_L, toes=25)
    hanging(140, torso=(4, 0, 0), head=(18, 0, -4), hl=(0.04, -0.24, 1.42), rl=(70, 0, -90), toes=25)
    hanging(152, torso=(4, 0, 0), head=(20, 0, -8), hl=(0.06, -0.23, 1.38), rl=(-40, 0, -90), toes=25)
    # Both hands, flexing.
    hanging(166, torso=(5, 0, 0), head=(22, 0, 0), hl=(0.15, -0.33, 1.08), rl=FRONT_L, hr=(-0.15, -0.33, 1.08),
            rr=FRONT_R, toes=25)
    hanging(178, torso=(5, 0, 0), head=(24, 0, 2), hl=(0.13, -0.35, 1.1), rl=(50, 0, -90), hr=(-0.13, -0.35, 1.1),
            rr=(50, 0, 90), toes=25)
    # It looks around the room: left, far over its right shoulder toward the window and the sun, then ahead.
    hanging(196, torso=(0, 0, 14), head=(-4, 0, 38), hl=(0.24, -0.06, 0.74), hr=(-0.22, -0.06, 0.72), toes=25)
    hanging(210, torso=(0, 0, 16), head=(-8, 0, 42), hl=(0.24, -0.06, 0.74), hr=(-0.22, -0.06, 0.72), toes=25)
    hanging(230, torso=(-3, 0, -24), head=(-14, 0, -58), pelvis=(0, 0, -6), toes=25)
    hanging(246, torso=(-3, 0, -26), head=(-16, 0, -62), pelvis=(0, 0, -6), toes=25)
    hanging(262, torso=(0, 0, 0), head=(4, 0, 0), toes=25)
    # It finds the rod: looks down, takes it in both hands under its hips.
    hanging(272, torso=(12, 0, 0), head=(36, 0, 0), hl=(0.06, -0.07, 0.74), rl=(0, 60, 0), hr=(-0.06, -0.07, 0.74),
            rr=(0, -60, 0), toes=30)
    # It rocks forward to pull itself off the tip.
    body(282, root=(0, -0.05, HANG + 0.02), torso=(18, 0, 0), head=(20, 0, 0))
    hand(282, "L", (0.07, -0.05, 0.72), (0, 60, 0)); hand(282, "R", (-0.07, -0.05, 0.72), (0, -60, 0))
    foot(282, "L", FOOT_L + V((0.01, 0.08, 0.04)), (40, 0, 0)); foot(282, "R", FOOT_R + V((-0.01, 0.08, 0.04)), (40, 0, 0))
    poles(282)
    body(290, root=(0, 0.02, HANG + 0.06), torso=(4, 0, 0), head=(6, 0, 0))
    hand(290, "L", (0.07, -0.05, 0.7), (0, 60, 0)); hand(290, "R", (-0.07, -0.05, 0.7), (0, -60, 0))
    foot(290, "L", FOOT_L + V((0.01, 0.02, 0.04)), (30, 0, 0)); foot(290, "R", FOOT_R + V((-0.01, 0.02, 0.04)), (30, 0, 0))
    poles(290)
    # Off the tip: it topples forward, the arms flying out.
    root = (0, -0.3, 0.2)
    body(300, root=root, pelvis=(28, 0, 0), torso=(10, 0, 0), head=(-20, 0, 0))
    handw(300, "L", flat(root, (0.42, -0.35, 1.0)), (0, 20, -60), root)
    handw(300, "R", flat(root, (-0.42, -0.35, 1.0)), (0, -20, 60), root)
    footw(300, "L", flat(root, FOOT_L + V((0.02, 0.15, 0.02))), (40, 0, 0), root)
    footw(300, "R", flat(root, FOOT_R + V((-0.02, 0.2, 0.02))), (40, 0, 0), root)
    poles(300)
    root = (0, -0.75, -0.12)
    body(308, root=root, pelvis=(58, 0, 0), torso=(10, 0, 0), head=(-40, 0, 0))
    handw(308, "L", flat(root, (0.3, -0.62, 0.25)), (0, 0, -90), root)
    handw(308, "R", flat(root, (-0.3, -0.62, 0.25)), (0, 0, 90), root)
    footw(308, "L", flat(root, (0.1, 0.35, 0.08)), (-40, 0, 0), root)
    footw(308, "R", flat(root, (-0.1, 0.4, 0.1)), (-40, 0, 0), root)
    poles(308)
    # Lands on its hands and knees (the game puffs dust here, frame 312), then sinks a little more.
    R4 = (0, -0.9, -0.37)
    all_fours(312, R4)
    all_fours(316, (0, -0.9, -0.4), head=(-30, 0, 0))
    all_fours(324, R4, head=(-20, 0, 0))
    # On all fours, catching its breath, shaking its head.
    all_fours(336, R4, head=(-20, 0, 0), breathe=1)
    all_fours(344, R4, head=(-24, 0, 16))
    all_fours(350, R4, head=(-24, 0, -16))
    all_fours(356, R4, head=(-26, 0, 10))
    all_fours(364, R4, head=(-40, 0, 0), breathe=1)
    # One foot up, then a knee: it pushes on its thigh.
    root = (0, -0.95, -0.24)
    body(380, root=root, pelvis=(30, 0, 0), torso=(14, 0, 0), head=(-10, 0, 0))
    handw(380, "L", flat(root, (0.2, -0.55, 0.36)), (0, 60, -20), root)
    handw(380, "R", flat(root, (-0.25, -0.45, 0.03)), (0, 0, 90), root)
    footw(380, "L", flat(root, (0.12, -0.32, 0.08)), (0, 0, 0), root)
    footw(380, "R", flat(root, (-0.1, 0.34, 0.05)), (-80, 0, 0), root)
    poles(380)
    # Stands up, arms out, wobbling.
    root = (0, -1.0, -0.06)
    body(394, root=root, pelvis=(10, 0, 0), pelvis_loc=(0, 0, -0.02), torso=(10, 0, 0), head=(0, 0, 0))
    handw(394, "L", flat(root, (0.4, -0.15, 0.92)), (0, 40, 0), root)
    handw(394, "R", flat(root, (-0.4, -0.15, 0.92)), (0, -40, 0), root)
    footw(394, "L", flat(root, FOOT_L + V((0.04, 0, 0.06))), (0, 0, 0), root)
    footw(394, "R", flat(root, FOOT_R + V((-0.04, 0.05, 0.06))), (0, 0, -8), root)
    poles(394)
    standing(402, E, torso=(-2, 0, 6), pelvis=(0, 0, -4), head=(0, 0, -6), hl=(0.48, -0.05, 1.0), rl=(0, 20, 0),
             hr=(-0.48, -0.05, 1.0), rr=(0, -20, 0))
    standing(408, E, torso=(-1, 0, -7), pelvis=(0, 0, 4), head=(0, 0, 6), hl=(0.46, -0.05, 1.02), rl=(0, 20, 0),
             hr=(-0.46, -0.05, 0.98), rr=(0, -20, 0))
    standing(414, E, torso=(1, 0, 3), head=(0, 0, -2), hl=(0.38, -0.04, 0.9), rl=(0, 40, 0), hr=(-0.38, -0.04, 0.9),
             rr=(0, -40, 0))
    # On its feet: it looks at its hands once more, then at the brushes lying ahead.
    standing(424, E, torso=(6, 0, 0), head=(24, 0, 0), hl=(0.15, -0.32, 1.02), rl=FRONT_L, hr=(-0.15, -0.32, 1.02),
             rr=FRONT_R)
    standing(440, E, torso=(8, 0, 0), head=(34, 0, 0))
    finish(a)


def build_pick_up():
    """From where Awaken ends (the entity has moved there): takes the two brushes off the floor, then puts them on its
    back. Frames: takes them at 38, lets go of them on the back at 90."""
    a = new_clip("PickUp", 108, False)
    O = V((0, 0, 0))
    standing(0, O, torso=(8, 0, 0), head=(34, 0, 0))
    standing(12, O, torso=(10, 0, 0), head=(38, 0, 6))
    # Crouches, reaching for the handles.
    root = (0, -0.06, -0.36)
    body(30, root=root, pelvis=(24, 0, 0), torso=(26, 0, 0), head=(14, 0, 0))
    handw(30, "L", GRIP_L + V((0, 0, 0.08)), (0, 70, -20), root)
    handw(30, "R", GRIP_R + V((0, 0, 0.08)), (0, -70, 20), root)
    footw(30, "L", FOOT_L + V((0.06, 0, 0)), (0, 0, 0), root)
    footw(30, "R", FOOT_R + V((-0.06, 0.06, 0)), (0, 0, -8), root)
    poles(30)
    root = (0, -0.08, -0.4)
    body(38, root=root, pelvis=(28, 0, 0), torso=(28, 0, 0), head=(10, 0, 0))
    handw(38, "L", GRIP_L, (0, 80, -20), root)
    handw(38, "R", GRIP_R, (0, -80, 20), root)
    footw(38, "L", FOOT_L + V((0.06, 0, 0)), (0, 0, 0), root)
    footw(38, "R", FOOT_R + V((-0.06, 0.06, 0)), (0, 0, -8), root)
    poles(38)
    # Stands with them, looks at one, then the other.
    standing(56, O, torso=(4, 0, 0), head=(16, 0, 14), hl=(0.3, -0.2, 0.8), rl=(0, 70, 0), hr=(-0.3, -0.2, 0.8),
             rr=(0, -70, 0))
    standing(66, O, torso=(4, 0, 0), head=(16, 0, -14), hl=(0.3, -0.2, 0.82), rl=(0, 70, 0), hr=(-0.3, -0.2, 0.82),
             rr=(0, -70, 0))
    # Brings them round behind its hips, the torso turning a little each way.
    standing(80, O, torso=(-4, 0, 0), head=(-4, 0, 0), hl=HIP_L + V((0.06, 0.02, 0.06)), rl=(0, 80, 0),
             hr=HIP_R + V((-0.06, 0.02, 0.06)), rr=(0, -80, 0))
    standing(90, O, torso=(-6, 0, 0), head=(-6, 0, 0), hl=HIP_L, rl=(0, 80, 0), hr=HIP_R, rr=(0, -80, 0))
    standing(108, O)
    finish(a)


def build_draw(name, side):
    """Takes the brush of `side` off the back: the hand behind the hip at frame 5, back in front at 12."""
    a = new_clip(name, 12, False)
    s = 1 if side == "L" else -1
    O = V((0, 0, 0))
    standing(0, O)
    hip = HIP_L if side == "L" else HIP_R
    rot = (0, 80 * s, 0)
    if side == "L":
        standing(5, O, torso=(-4, 0, 10), head=(0, 0, 14), hl=hip, rl=rot)
    else:
        standing(5, O, torso=(-4, 0, -10), head=(0, 0, -14), hr=hip, rr=rot)
    standing(12, O)
    finish(a)


def build_sheathe(name, sides):
    """Puts the brushes of `sides` back on the back: the hands behind the hips at 9, let go there, back at 20."""
    a = new_clip(name, 20, False)
    O = V((0, 0, 0))
    standing(0, O)
    hl = HIP_L if "L" in sides else None
    hr = HIP_R if "R" in sides else None
    turn = 0 if len(sides) == 2 else (10 if sides == "L" else -10)
    standing(9, O, torso=(-6, 0, turn), head=(-4, 0, turn), hl=hl, rl=(0, 80, 0) if hl else DOWN_L, hr=hr,
             rr=(0, -80, 0) if hr else DOWN_R)
    standing(12, O, torso=(-5, 0, turn), head=(-4, 0, turn), hl=hl, rl=(0, 80, 0) if hl else DOWN_L, hr=hr,
             rr=(0, -80, 0) if hr else DOWN_R)
    standing(20, O)
    finish(a)


def build_new():
    build_awaken(); build_pick_up()
    build_draw("DrawLeft", "L"); build_draw("DrawRight", "R")
    build_sheathe("SheatheLeft", "L"); build_sheathe("SheatheRight", "R"); build_sheathe("SheatheBoth", "LR")
