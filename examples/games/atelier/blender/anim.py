# Builds the mannequin's clips on its rig (Mannequin_Rig): run in Blender with the rigged file open.
# Front is -Y, the character's left is +X, Z up. The arms and legs are IK chains: the clips move IK_Hand.*, IK_Foot.*
# (positions in the armature's space, relative to their rest place) and turn Pelvis, Torso, Head; Root carries the
# whole body (the stand clip lifts it, Detach moves it forward: the game moves the entity by Detach's end offset).
import bpy, math
from mathutils import Vector, Quaternion, Euler, Matrix

FPS = 24
arm = bpy.data.objects["Mannequin"]
pose = arm.pose
bones = arm.data.bones

def rest_rot(name):
    return bones[name].matrix_local.to_3x3()

def set_loc(name, armature_offset):
    """Places a bone whose parent is Root (or nothing) at its rest head plus an offset in the armature's space."""
    pb = pose.bones[name]
    pb.location = rest_rot(name).inverted() @ Vector(armature_offset)

def set_rot(name, euler_deg_armature):
    """Turns a bone by an XYZ rotation (degrees) given in the armature's space, about its own head."""
    pb = pose.bones[name]
    r = rest_rot(name)
    q_arm = Euler([math.radians(a) for a in euler_deg_armature], 'XYZ').to_matrix()
    local = r.inverted() @ q_arm @ r
    if pb.rotation_mode == 'QUATERNION':
        pb.rotation_quaternion = local.to_quaternion()
    else:
        pb.rotation_euler = local.to_euler(pb.rotation_mode)

def key(frame, name, loc=None, rot=None):
    pb = pose.bones[name]
    if loc is not None:
        set_loc(name, loc)
        pb.keyframe_insert("location", frame=frame)
    if rot is not None:
        set_rot(name, rot)
        path = "rotation_quaternion" if pb.rotation_mode == 'QUATERNION' else "rotation_euler"
        pb.keyframe_insert(path, frame=frame)

# Rest heads (armature space), to write targets as absolute places.
HAND_L = bones["IK_Hand.L"].head_local.copy()
HAND_R = bones["IK_Hand.R"].head_local.copy()
FOOT_L = bones["IK_Foot.L"].head_local.copy()
FOOT_R = bones["IK_Foot.R"].head_local.copy()

def hand(frame, side, at, rot=(0, 0, 0)):
    """A hand at an absolute place (armature space, Root not counted)."""
    rest = HAND_L if side == "L" else HAND_R
    key(frame, "IK_Hand." + side, loc=Vector(at) - rest, rot=rot)

def foot(frame, side, at, rot=(0, 0, 0)):
    rest = FOOT_L if side == "L" else FOOT_R
    key(frame, "IK_Foot." + side, loc=Vector(at) - rest, rot=rot)

# Arms hanging: the hand bone turned to point down (+X turned to -Z for the left).
DOWN_L = (0, 80, 0)
DOWN_R = (0, -80, 0)

def body(frame, root=(0, 0, 0), pelvis=(0, 0, 0), pelvis_loc=(0, 0, 0), torso=(0, 0, 0), head=(0, 0, 0)):
    key(frame, "Root", loc=root, rot=(0, 0, 0))
    key(frame, "Pelvis", loc=pelvis_loc, rot=pelvis)
    key(frame, "Torso", rot=torso)
    key(frame, "Head", rot=head)

def poles(frame):
    for n in ("Pole_Elbow.L", "Pole_Elbow.R", "Pole_Knee.L", "Pole_Knee.R"):
        key(frame, n, loc=(0, 0, 0), rot=(0, 0, 0))

def new_clip(name, frames, loop):
    a = bpy.data.actions.get(name)
    if a:
        bpy.data.actions.remove(a)
    a = bpy.data.actions.new(name)
    a.use_fake_user = True
    arm.animation_data_create()
    arm.animation_data.action = a
    for pb in pose.bones:
        pb.location = (0, 0, 0); pb.rotation_quaternion = (1, 0, 0, 0); pb.rotation_euler = (0, 0, 0)
    a.frame_range = (0, frames)
    a.use_frame_range = True
    a.use_cyclic = loop
    return a

def finish(a, smooth=True):
    for fc in iter_fcurves(a):
        for k in fc.keyframe_points:
            k.interpolation = 'BEZIER'
            k.handle_left_type = k.handle_right_type = 'AUTO_CLAMPED'
        fc.update()

def iter_fcurves(a):
    try:
        for layer in a.layers:
            for strip in layer.strips:
                for bag in strip.channelbags:
                    yield from bag.fcurves
    except AttributeError:
        yield from a.fcurves

# The idle stance: weight even, arms relaxed, a little out from the body.
STAND_HAND_L = (0.27, -0.02, 0.66)
STAND_HAND_R = (-0.27, -0.02, 0.66)

def stance(frame, root=(0, 0, 0), breathe=0.0):
    body(frame, root=root, pelvis_loc=(0, 0, -0.015 - breathe * 0.01), torso=(2 + breathe * 2, 0, 0), head=(-2 - breathe, 0, 0))
    hand(frame, "L", Vector(STAND_HAND_L) + Vector((0, 0, breathe * 0.006)), DOWN_L)
    hand(frame, "R", Vector(STAND_HAND_R) + Vector((0, 0, breathe * 0.006)), DOWN_R)
    foot(frame, "L", FOOT_L + Vector((0.02, 0, 0)))
    foot(frame, "R", FOOT_R + Vector((-0.02, 0.03, 0)), (0, 0, -8))
    poles(frame)

V = Vector
FRONT_L = (0, 0, -90)   # a hand pointing forward
FRONT_R = (0, 0, 90)
TOES_DOWN = (40, 0, 0)
HANG = 0.12             # the stand lifts the body this much: the feet hang over its base

def hang_pose(frame, sway=0.0):
    """On the stand, lifeless: the rod in the pelvis, head dropped, arms and feet hanging."""
    body(frame, root=(0, 0, HANG), pelvis=(0, 0, sway), torso=(4, 0, -sway), head=(14, 0, sway * 2))
    hand(frame, "L", (0.2, -0.03, 0.68), DOWN_L)
    hand(frame, "R", (-0.2, -0.03, 0.68), DOWN_R)
    foot(frame, "L", FOOT_L + V((0.01, 0.04, 0.03)), TOES_DOWN)
    foot(frame, "R", FOOT_R + V((-0.01, 0.04, 0.03)), TOES_DOWN)
    poles(frame)

def build_on_stand():
    a = new_clip("OnStand", 48, True)
    hang_pose(0, 0.0); hang_pose(24, 1.0); hang_pose(48, 0.0)
    finish(a)

END = V((0, -0.48, 0))  # where Detach leaves the body: the game moves the entity by this (engine: 0.48 m forward)

def build_detach():
    a = new_clip("Detach", 144, False)
    hang_pose(0); hang_pose(18)
    # wakes up: the head lifts and looks left, then right
    body(30, root=(0, 0, HANG), torso=(0, 0, 0), head=(-6, 0, 28))
    body(42, root=(0, 0, HANG), torso=(0, 0, 0), head=(-4, 0, -28))
    for f in (30, 42):
        hand(f, "L", (0.21, -0.04, 0.7), DOWN_L); hand(f, "R", (-0.21, -0.04, 0.7), DOWN_R)
        foot(f, "L", FOOT_L + V((0.01, 0.03, 0.03)), (25, 0, 0)); foot(f, "R", FOOT_R + V((-0.01, 0.03, 0.03)), (25, 0, 0))
    # looks at its hands
    body(52, root=(0, 0, HANG), torso=(6, 0, 0), head=(22, 0, 0))
    hand(52, "L", (0.16, -0.3, 1.0), FRONT_L); hand(52, "R", (-0.16, -0.3, 1.0), FRONT_R)
    foot(52, "L", FOOT_L + V((0.01, 0.0, 0.02)), (15, 0, 0)); foot(52, "R", FOOT_R + V((-0.01, 0.0, 0.02)), (15, 0, 0))
    # grabs the rod under it
    body(64, root=(0, 0, HANG), torso=(14, 0, 0), head=(18, 0, 0))
    hand(64, "L", (0.06, -0.07, 0.74), (0, 60, 0)); hand(64, "R", (-0.06, -0.07, 0.74), (0, -60, 0))
    foot(64, "L", FOOT_L + V((0.02, 0.06, 0.06)), (30, 0, 0)); foot(64, "R", FOOT_R + V((-0.02, 0.06, 0.06)), (30, 0, 0))
    # pushes itself up, off the rod (the pelvis clears its tip)
    body(78, root=(0, 0, 0.27), torso=(10, 0, 0), head=(4, 0, 0))
    hand(78, "L", (0.07, -0.07, 0.86 - 0.27), (0, 70, 0)); hand(78, "R", (-0.07, -0.07, 0.86 - 0.27), (0, -70, 0))
    foot(78, "L", FOOT_L + V((0.03, -0.02, 0.1)), (20, 0, 0)); foot(78, "R", FOOT_R + V((-0.03, -0.02, 0.1)), (20, 0, 0))
    # hops forward, arms out for balance, legs tucked
    body(86, root=(0, -0.22, 0.32), torso=(-4, 0, 0), head=(-6, 0, 0))
    hand(86, "L", (0.5, -0.1, 1.05), (0, 20, 0)); hand(86, "R", (-0.5, -0.1, 1.05), (0, -20, 0))
    foot(86, "L", FOOT_L + V((0.03, 0.05, 0.14)), (10, 0, 0)); foot(86, "R", FOOT_R + V((-0.03, 0.08, 0.12)), (10, 0, 0))
    # falls, legs reaching down
    body(93, root=(0, -0.42, 0.1), torso=(0, 0, 0), head=(4, 0, 0))
    hand(93, "L", (0.48, -0.08, 1.0), (0, 30, 0)); hand(93, "R", (-0.48, -0.08, 1.0), (0, -30, 0))
    foot(93, "L", FOOT_L + V((0.02, 0, 0)), (8, 0, 0)); foot(93, "R", FOOT_R + V((-0.02, 0.02, 0)), (8, 0, 0))
    # lands: the feet touch, the knees take it
    body(97, root=END, pelvis_loc=(0, 0, -0.02), torso=(6, 0, 0), head=(6, 0, 0))
    body(102, root=END, pelvis_loc=(0, 0.02, -0.15), torso=(18, 0, 0), head=(-6, 0, 0))
    for f in (97, 102):
        foot(f, "L", FOOT_L + V((0.04, 0, 0))); foot(f, "R", FOOT_R + V((-0.04, 0.02, 0)), (0, 0, -8))
    hand(97, "L", (0.42, -0.12, 0.9), (0, 50, 0)); hand(97, "R", (-0.42, -0.12, 0.9), (0, -50, 0))
    hand(102, "L", (0.34, -0.25, 0.62), (0, 60, -30)); hand(102, "R", (-0.34, -0.25, 0.62), (0, -60, 30))
    # stands up and looks at its hands, wondering
    stance(114, root=END)
    body(124, root=END, pelvis_loc=(0, 0, -0.015), torso=(6, 0, 0), head=(24, 0, 6))
    hand(124, "L", (0.15, -0.32, 1.02), FRONT_L); hand(124, "R", (-0.15, -0.32, 1.02), FRONT_R)
    foot(124, "L", FOOT_L + V((0.02, 0, 0))); foot(124, "R", FOOT_R + V((-0.02, 0.03, 0)), (0, 0, -8))
    body(132, root=END, pelvis_loc=(0, 0, -0.015), torso=(4, 0, 0), head=(18, 0, -10))
    hand(132, "L", (0.18, -0.3, 1.0), FRONT_L); hand(132, "R", (-0.18, -0.3, 1.0), FRONT_R)
    foot(132, "L", FOOT_L + V((0.02, 0, 0))); foot(132, "R", FOOT_R + V((-0.02, 0.03, 0)), (0, 0, -8))
    stance(144, root=END)
    finish(a)

def build_idle():
    a = new_clip("Idle", 48, True)
    stance(0, breathe=0.0); stance(24, breathe=1.0); stance(48, breathe=0.0)
    finish(a)

def walk_foot(frame, side, phase):
    """phase 0: contact in front; 0.5: pushing off behind; between 0.5 and 1 the foot swings forward, lifted."""
    rest = FOOT_L if side == "L" else FOOT_R
    stride = 0.26
    if phase <= 0.5:
        y = -stride + (phase / 0.5) * 2 * stride; z = 0.0
        rot = (-12, 0, 0) if phase == 0 else ((22, 0, 0) if phase == 0.5 else (0, 0, 0))
    else:
        t = (phase - 0.5) / 0.5
        y = stride - t * 2 * stride; z = 0.13 * math.sin(math.pi * t)
        rot = (10 * (1 - t), 0, 0)
    foot(frame, side, rest + V((0, y, z)), rot)

def build_walk():
    n = 24
    a = new_clip("Walk", n, True)
    for f in range(0, n + 1, 3):
        p = f / n
        pl = p % 1.0; pr = (p + 0.5) % 1.0
        walk_foot(f, "L", pl); walk_foot(f, "R", pr)
        bob = -0.035 * (0.5 + 0.5 * math.cos(4 * math.pi * p))
        twist = 6 * math.cos(2 * math.pi * p)
        body(f, pelvis_loc=(0, 0, bob - 0.01), pelvis=(0, 0, twist), torso=(5, 0, -twist * 1.6), head=(-3, 0, twist * 0.6))
        swing = 0.16 * math.cos(2 * math.pi * p)   # left hand back while the left foot is in front
        hand(f, "L", (0.25, -0.02 + swing, 0.68 + 0.04 * max(0, -swing / 0.16)), DOWN_L)
        hand(f, "R", (-0.25, -0.02 - swing, 0.68 + 0.04 * max(0, swing / 0.16)), DOWN_R)
        poles(f)
    finish(a)

def mirror(v):
    return (-v[0], v[1], v[2])

def mirror_rot(r):
    return (r[0], -r[1], -r[2])

def build_strike(name, side):
    """side L strikes with the left hand (the blue brush), R with the right (the red one)."""
    a = new_clip(name, 20, False)
    s = 1 if side == "L" else -1
    other = "R" if side == "L" else "L"
    def m(v): return v if side == "L" else mirror(v)
    def mr(r): return r if side == "L" else mirror_rot(r)
    stance(0)
    # wind up: the hand up behind the shoulder, the torso turned away
    body(5, pelvis=(0, 0, 8 * s), pelvis_loc=(0, 0.02, -0.03), torso=(-6, 0, 22 * s), head=(0, 0, -14 * s))
    hand(5, side, m((0.3, 0.16, 1.52)), mr((0, -95, 0)))
    hand(5, other, m((-0.3, -0.18, 0.85)), mr((0, 0, 70)))
    # the strike: down and across, in front
    body(9, pelvis=(0, 0, -10 * s), pelvis_loc=(0, -0.03, -0.06), torso=(16, 0, -26 * s), head=(10, 0, 8 * s))
    hand(9, side, m((-0.02, -0.6, 0.98)), mr((0, 40, -90)))
    hand(9, other, m((-0.3, 0.12, 0.72)), mr((0, -60, 0)))
    # follows through
    body(12, pelvis=(0, 0, -12 * s), pelvis_loc=(0, -0.03, -0.07), torso=(20, 0, -32 * s), head=(12, 0, 10 * s))
    hand(12, side, m((-0.22, -0.42, 0.72)), mr((0, 70, -110)))
    hand(12, other, m((-0.32, 0.1, 0.7)), mr((0, -70, 0)))
    for f in (5, 9, 12):
        foot(f, side, (FOOT_L if side == "L" else FOOT_R) + V((0.03 * s, -0.06, 0)))
        foot(f, other, (FOOT_R if side == "L" else FOOT_L) + V((-0.03 * s, 0.08, 0)), (0, 0, -10 * s))
        poles(f)
    stance(20)
    finish(a)

def build_all():
    build_on_stand(); build_detach(); build_idle(); build_walk()
    build_strike("StrikeLeft", "L"); build_strike("StrikeRight", "R")
