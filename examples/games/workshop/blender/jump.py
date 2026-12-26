# The mannequin's jump: keys three clips on the Atelier's rig, next to those it has, and writes mannequin_rigged.glb.
#   JumpUp    off the ground and up, then held: 8 frames, about what the way up takes (rules.jumpSpeed, rules.gravity)
#   Fall      in the air, for as long as it lasts: loops
#   JumpLand  the knees take it, then it stands: 10 frames
# The game moves the mannequin: the clips stay in place, their feet where the ground would be.
# blender -b --python jump.py -- <game/assets/models>
import os, sys, tempfile
import bpy

out = os.path.abspath(sys.argv[-1])
atelier = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "atelier", "blender")
bpy.ops.wm.open_mainfile(filepath=os.path.join(atelier, "mannequin_rigged.blend"))
# export.py saves the open file: a copy, so that the Atelier's rig stays as it is.
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(tempfile.mkdtemp(), "mannequin_rigged.blend"))
exec(open(os.path.join(atelier, "anim.py")).read())  # the helpers: body, hand, foot, stance... (front is -Y, Z up)


def feet(frame, left, right, turn_left=(0, 0, 0), turn_right=(0, 0, 0)):
    """The feet, from where they rest."""
    foot(frame, "L", FOOT_L + V(left), turn_left); foot(frame, "R", FOOT_R + V(right), turn_right)
    poles(frame)


def hands(frame, left, right, turn_left=DOWN_L, turn_right=DOWN_R):
    hand(frame, "L", left, turn_left); hand(frame, "R", right, turn_right)


def build_jump_up():
    a = new_clip("JumpUp", 8, False)
    # already pushing: the arms behind, up on its toes
    body(0, pelvis_loc=(0, -0.02, -0.03), torso=(12, 0, 0), head=(-8, 0, 0))
    hands(0, (0.3, 0.16, 0.72), (-0.3, 0.16, 0.72))
    feet(0, (0.02, 0.05, 0.03), (-0.02, 0.07, 0.03), (28, 0, 0), (28, 0, 0))
    # the arms pull it up, one knee leads
    body(3, pelvis_loc=(0, -0.02, 0.01), pelvis=(0, 0, 4), torso=(2, 0, -6), head=(-10, 0, 2))
    hands(3, (0.4, -0.34, 1.28), (-0.42, -0.26, 1.2), (0, 0, -60), (0, 0, 60))
    feet(3, (0.02, 0.16, 0.08), (-0.02, -0.14, 0.3), (45, 0, 0), (20, 0, 0))
    # the top: arms out, legs gathered
    body(8, pelvis_loc=(0, 0, 0), pelvis=(0, 0, 5), torso=(8, 0, -7), head=(2, 0, 2))
    hands(8, (0.56, -0.16, 1.3), (-0.58, -0.08, 1.24), (0, 10, -20), (0, -10, 20))
    feet(8, (0.03, 0.2, 0.25), (-0.03, -0.14, 0.36), (45, 0, 0), (12, 0, 0))
    finish(a)


def build_fall():
    a = new_clip("Fall", 16, True)
    for f, up in ((0, 0), (8, 1), (16, 0)):      # the arms look for balance, the legs for the ground
        body(f, pelvis_loc=(0, 0, 0), pelvis=(0, 0, 3), torso=(10, 0, -4 + 2 * up), head=(12, 0, 2))
        hands(f, (0.56, -0.1, 1.38 + 0.07 * up), (-0.56, -0.06, 1.42 - 0.07 * up), (0, -8, -15), (0, 8, 15))
        feet(f, (0.04, 0.12 - 0.03 * up, 0.1), (-0.04, -0.1 + 0.03 * up, 0.13), (28, 0, 0), (8, 0, 0))
    finish(a)


def build_land():
    a = new_clip("JumpLand", 10, False)
    body(0, pelvis_loc=(0, 0, -0.04), torso=(10, 0, 0), head=(8, 0, 0))
    hands(0, (0.5, -0.12, 1.12), (-0.5, -0.1, 1.12), (0, 25, -20), (0, -25, 20))
    body(3, pelvis_loc=(0, 0.04, -0.19), torso=(24, 0, 0), head=(-8, 0, 0))
    hands(3, (0.4, -0.2, 0.68), (-0.4, -0.18, 0.68), (0, 60, -20), (0, -60, 20))
    for f in (0, 3): feet(f, (0.05, 0.04, 0), (-0.05, -0.05, 0), (0, 0, 6), (0, 0, -8))
    stance(10)
    finish(a)


build_jump_up(); build_fall(); build_land()
exec(open(os.path.join(atelier, "export.py")).read(), {"OUT": out})
