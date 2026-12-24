# The strip every stroke of paint is drawn with: a flat grid, x along the stroke (0 to 1), y across (-0.5 to 0.5),
# facing Blender -y (the engine's +z). shaders/stroke.glsl bends it.
import bpy, bmesh, sys
bpy.ops.wm.read_factory_settings(use_empty=True)
NX, NY = 14, 8
bm = bmesh.new()
v = [[bm.verts.new((i / NX, 0, j / NY - 0.5)) for i in range(NX + 1)] for j in range(NY + 1)]
for j in range(NY):
    for i in range(NX):
        bm.faces.new((v[j][i], v[j][i + 1], v[j + 1][i + 1], v[j + 1][i]))
me = bpy.data.meshes.new("Stroke"); bm.to_mesh(me)
o = bpy.data.objects.new("Stroke", me); bpy.context.collection.objects.link(o); o.select_set(True)
bpy.ops.export_scene.gltf(filepath=sys.argv[-1], export_format='GLB', use_selection=True, export_yup=True)
