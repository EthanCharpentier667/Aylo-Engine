# AwakenTopple, fifth pass (exec anim.py to anim8.py first): it takes its time over its hands. It raises them, turns
# them over and back, looks at the left one, then at the right one, lowers them, looks down at itself, and sees the
# brushes. The clip is 312 frames long, 40 more than before.
LENGTH9 = 312


def build_look9():
    a = bpy.data.actions["AwakenTopple"]
    arm.animation_data.action = a
    a.frame_range = (0, LENGTH9)
    drop_keys(a, 239, 400)
    E, f0 = E3, 238
    fl, fr = world(FOOT_LOCAL_L, E, 0), world(FOOT_LOCAL_R, E, 0)

    def at(f, **kw):
        pose_(f0 + f, root=E, fl=fl, fr=fr, feet_world=True, **kw)
    at(12, torso=(6, 0, 0), head=(26, 0, 0), hl=(0.16, -0.34, 1.05), hr=(-0.16, -0.34, 1.05))
    at(17, torso=(6, 0, 0), head=(26, 0, 1), hl=(0.165, -0.34, 1.055), hr=(-0.158, -0.342, 1.05))
    at(27, torso=(6, 0, 1), head=(25, 0, 4), hl=(0.18, -0.33, 1.07), hr=(-0.15, -0.35, 1.03), wl=(0, 80, 0), wr=(0, -80, 0))
    at(37, torso=(6, 0, 4), head=(23, 0, 15), hl=(0.17, -0.35, 1.13), hr=(-0.17, -0.31, 0.98), wl=(0, 15, 0), wr=(0, -70, 0))
    at(49, torso=(6, 0, -4), head=(23, 0, -15), hl=(0.18, -0.31, 0.99), hr=(-0.17, -0.35, 1.13), wl=(0, 25, 0), wr=(0, -5, 0))
    at(55, torso=(6, 0, -3), head=(24, 0, -11), hl=(0.185, -0.3, 0.98), hr=(-0.17, -0.345, 1.12), wl=(0, 20, 0), wr=(0, -30, 0))
    at(64, torso=(10, 0, 0), head=(36, 0, 0))
    # It looks to its left at the brushes, the way PickUp turns: PickUp starts from this pose.
    at(74, torso=(6, 0, 10), head=(30, 0, 30))
    finish(a)
    impacts(a, {132, 138, 141})
    fix_quats(a)
