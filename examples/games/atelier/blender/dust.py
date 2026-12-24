# A dust puff: a lumpy low icosphere, radius 1, for the Atelier (models/dust.glb).
import bpy, sys, random
out = sys.argv[sys.argv.index("--") + 1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=1.0)
o = bpy.context.active_object
o.name = "Dust"
random.seed(4)
for v in o.data.vertices:
    v.co *= 0.85 + random.random() * 0.3
for p in o.data.polygons:
    p.use_smooth = True
bpy.ops.export_scene.gltf(filepath=out, export_format='GLB', use_selection=True, export_yup=True, export_materials='NONE')
