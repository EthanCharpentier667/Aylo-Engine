# Makes the root motion test model of tests/plugins/data/ (run from the repository root):
#   /Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup --python tests/plugins/data/make_root_motion.py
# The bar of make_skinned.py, skinned to "Root" and "Tip", with two actions on the root bone, over one second (frames 1
# to 25 at 24 frames per second): "Walk" moves it 2 m forward, "Turn" turns it 90 degrees to its left, in place. Blender
# is Z up and -Y forward; the glTF exporter turns Z up into Y up, so forward is +Z in the file. Written as root_walk.glb.
# With "-- lying" at the end of the command, the root bone lies along the ground, its tail forward, so its own z points up:
# written as root_lying.glb.
import math
import os
import sys

import bpy
from mathutils import Matrix

OUT = os.path.join(os.getcwd(), "tests", "plugins", "data")
LYING = "lying" in sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else False

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.edit.keyframe_new_interpolation_type = "LINEAR"
scene = bpy.context.scene
scene.render.fps = 24
scene.frame_start = 1
scene.frame_end = 25

armature_data = bpy.data.armatures.new("Armature")
armature = bpy.data.objects.new("Armature", armature_data)
scene.collection.objects.link(armature)
bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="EDIT")
root = armature_data.edit_bones.new("Root")
root.head = (0.0, 0.0, 0.0)
root.tail = (0.0, -1.0, 0.0) if LYING else (0.0, 0.0, 1.0)
tip = armature_data.edit_bones.new("Tip")
tip.head = (0.0, 0.0, 1.0)
tip.tail = (0.0, 0.0, 2.0)
tip.parent = root
tip.use_connect = not LYING
bpy.ops.object.mode_set(mode="OBJECT")

rings = [0.0, 1.0, 2.0]
corners = [(-0.1, -0.1), (0.1, -0.1), (0.1, 0.1), (-0.1, 0.1)]
vertices = [(x, y, z) for z in rings for (x, y) in corners]
faces = []
for ring in range(2):
    for side in range(4):
        a = ring * 4 + side
        b = ring * 4 + (side + 1) % 4
        faces.append((a, b, b + 4, a + 4))
mesh = bpy.data.meshes.new("Bar")
mesh.from_pydata(vertices, [], faces)
bar = bpy.data.objects.new("Bar", mesh)
scene.collection.objects.link(bar)
bar.parent = armature
modifier = bar.modifiers.new("Armature", "ARMATURE")
modifier.object = armature
root_group = bar.vertex_groups.new(name="Root")
tip_group = bar.vertex_groups.new(name="Tip")
root_group.add([0, 1, 2, 3, 4, 5, 6, 7], 1.0, "REPLACE")
tip_group.add([8, 9, 10, 11], 1.0, "REPLACE")

armature.animation_data_create()
pose_root = armature.pose.bones["Root"]
pose_root.rotation_mode = "QUATERNION"
rest = pose_root.bone.matrix_local.copy()


def keyed(name, last):
    """An action named `name` moving the root from rest at frame 1 to `last` (a world matrix applied) at frame 25."""
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    armature.animation_data.action = action
    for frame, world in ((1, Matrix.Identity(4)), (25, last)):
        scene.frame_set(frame)
        pose_root.matrix = world @ rest
        bpy.context.view_layer.update()
        pose_root.keyframe_insert("location", frame=frame)
        pose_root.keyframe_insert("rotation_quaternion", frame=frame)
    for layer in action.layers:  # Blender 5: the curves are in the action's layers
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for key in curve.keyframe_points:
                        key.interpolation = "LINEAR"
    track = armature.animation_data.nla_tracks.new()
    track.name = name
    track.strips.new(name, 1, action)
    armature.animation_data.action = None


keyed("Walk", Matrix.Translation((0.0, -2.0, 0.0)))
keyed("Turn", Matrix.Rotation(math.radians(90.0), 4, "Z"))
scene.frame_set(1)

bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "root_lying.glb" if LYING else "root_walk.glb"), export_format="GLB",
                          export_animations=True, export_apply=False, export_animation_mode="NLA_TRACKS", export_force_sampling=False)
