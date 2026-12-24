# AwakenTopple, fourth pass (exec anim.py to anim7.py first): the game lets the physics have the body from its feet
# touching the floor (131) to frame 160 (scripts/shared/rules.luau, rules.fall), and it ends flat on its belly. So the
# clip waits for it there: prone, its hands by its shoulders; then the arms push the chest up, the hips follow back
# onto the knees, and it goes on as before from all fours.
def drop_keys(a, first, last):
    for fc in iter_fcurves(a):
        for k in reversed([k for k in fc.keyframe_points if first <= k.co.x <= last]):
            fc.keyframe_points.remove(k)


def build_get_up8():
    a = bpy.data.actions["AwakenTopple"]
    arm.animation_data.action = a
    drop_keys(a, 143, 175)
    R4 = V((0, -1.14, -0.38))
    hands = [V((s * 0.27, R4.y - 0.6, 0.03)) for s in (1, -1)]
    feet = lambda back, z: [V((s * 0.1, R4.y + back, z)) for s in (1, -1)]

    def at(f, back, z, pelvis, torso, head, foot, wrists, rf=-80):
        fl, fr = feet(*foot)
        kneel(f, V((0, R4.y + back, z)), pelvis=(pelvis, 0, 0), torso=torso, head=head, hl=hands[0], hr=hands[1],
              fl_w=fl, fr_w=fr, rfl=(rf, 0, 0), rfr=(rf, 0, 0), wl=(wrists, 0, 0), wr=(wrists, 0, 0))
    for f in (148, 162):
        at(f, -0.2, -0.685, 88, (2, 0, 0), (-8, 0, 25), (0.5, 0.05), 70)
    at(169, -0.13, -0.6, 72, (-14, 0, 0), (-6, 0, 6), (0.57, 0.05), 70)   # the chest first
    at(177, 0, -0.38, 78, (6, 0, 0), (-28, 0, 0), (0.36, 0.05), 70)       # then the hips, back onto the knees
    finish(a)
    impacts(a, {132, 138, 141})
    fix_quats(a)
