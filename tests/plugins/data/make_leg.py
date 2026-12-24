# Makes the leg test model of tests/plugins/data/ (run from the repository root):
#   /Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup --python tests/plugins/data/make_leg.py
# A leg of three bones in a chain: "Hip" from 1 m up down to the knee, slightly forward, "Knee" down to the ankle on
# the ground, "Foot" forward along the ground, a box skinned to each, and no clip. Blender is Z up and -Y forward; the
# glTF exporter turns Z up into Y up, so the hip is at y = 1 and forward is +Z in the file. Written as leg.glb.
import os

import bpy

OUT = os.path.join(os.getcwd(), "tests", "plugins", "data")

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

armature_data = bpy.data.armatures.new("Armature")
armature = bpy.data.objects.new("Armature", armature_data)
scene.collection.objects.link(armature)
bpy.context.view_layer.objects.active = armature
bpy.ops.object.mode_set(mode="EDIT")
hip = armature_data.edit_bones.new("Hip")
hip.head = (0.0, 0.0, 1.0)
hip.tail = (0.0, -0.1, 0.5)
knee = armature_data.edit_bones.new("Knee")
knee.head = hip.tail
knee.tail = (0.0, 0.0, 0.0)
knee.parent = hip
knee.use_connect = True
foot = armature_data.edit_bones.new("Foot")
foot.head = knee.tail
foot.tail = (0.0, -0.2, 0.0)
foot.parent = knee
foot.use_connect = True
bpy.ops.object.mode_set(mode="OBJECT")

vertices = []
faces = []
groups = []
for name, (low, high) in (("Hip", (0.5, 1.0)), ("Knee", (0.0, 0.5)), ("Foot", (-0.05, 0.05))):
    first = len(vertices)
    for z in (low, high):
        for x, y in ((-0.05, -0.05), (0.05, -0.05), (0.05, 0.05), (-0.05, 0.05)):
            vertices.append((x, y, z))
    for side in range(4):
        a = first + side
        b = first + (side + 1) % 4
        faces.append((a, b, b + 4, a + 4))
    groups.append((name, list(range(first, first + 8))))
mesh = bpy.data.meshes.new("Leg")
mesh.from_pydata(vertices, [], faces)
leg = bpy.data.objects.new("Leg", mesh)
scene.collection.objects.link(leg)
leg.parent = armature
modifier = leg.modifiers.new("Armature", "ARMATURE")
modifier.object = armature
for name, indices in groups:
    leg.vertex_groups.new(name=name).add(indices, 1.0, "REPLACE")

bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "leg.glb"), export_format="GLB", export_animations=False,
                          export_apply=False)
