# Makes the skinned test models of tests/plugins/data/ (run from the repository root):
#   /Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup --python tests/plugins/data/make_skinned.py
# A bar 2 m tall along +Y, skinned to two bones: "Root" (0 to 1 m) and "Tip" (1 to 2 m, child of Root). The lower
# half of the bar follows Root, the upper half Tip. One action, "Bend", turns Tip by 90 degrees around X over one second
# (frames 1 to 25 at 24 frames per second). Written as skinned_bar.glb, skinned_bar.fbx, and bend_only.fbx (the
# armature and its action, no mesh, as Mixamo's "without skin" files).
import math
import os

import bpy

OUT = os.path.join(os.getcwd(), "tests", "plugins", "data")

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = 24
scene.frame_start = 1
scene.frame_end = 25

# Blender is Z up: the bar goes along +Z here, and the exporters turn Z up into Y up.
armature_data = bpy.data.armatures.new("Armature")
armature = bpy.data.objects.new("Armature", armature_data)
scene.collection.objects.link(armature)
bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="EDIT")
root = armature_data.edit_bones.new("Root")
root.head = (0.0, 0.0, 0.0)
root.tail = (0.0, 0.0, 1.0)
tip = armature_data.edit_bones.new("Tip")
tip.head = (0.0, 0.0, 1.0)
tip.tail = (0.0, 0.0, 2.0)
tip.parent = root
tip.use_connect = True
bpy.ops.object.mode_set(mode="OBJECT")

# The bar: 3 rings of 4 vertices at heights 0, 1 and 2, its sides only.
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
root_group.add([0, 1, 2, 3], 1.0, "REPLACE")
root_group.add([4, 5, 6, 7], 0.5, "REPLACE")
tip_group.add([4, 5, 6, 7], 0.5, "REPLACE")
tip_group.add([8, 9, 10, 11], 1.0, "REPLACE")

action = bpy.data.actions.new("Bend")
armature.animation_data_create()
armature.animation_data.action = action
pose_tip = armature.pose.bones["Tip"]
pose_tip.rotation_mode = "XYZ"
scene.frame_set(1)
pose_tip.rotation_euler = (0.0, 0.0, 0.0)
pose_tip.keyframe_insert("rotation_euler", frame=1)
pose_tip.rotation_euler = (math.radians(90.0), 0.0, 0.0)
pose_tip.keyframe_insert("rotation_euler", frame=25)
scene.frame_set(1)

bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "skinned_bar.glb"), export_format="GLB",
                          export_animations=True, export_apply=False)
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "skinned_bar.fbx"), add_leaf_bones=False,
                         bake_anim=True, bake_anim_use_all_actions=True, bake_anim_use_nla_strips=False)
bpy.ops.object.select_all(action="DESELECT")
armature.select_set(True)
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "bend_only.fbx"), use_selection=True, add_leaf_bones=False,
                         bake_anim=True, bake_anim_use_all_actions=True, bake_anim_use_nla_strips=False)
