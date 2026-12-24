import bpy, bmesh, sys, math, random
sys.path.insert(0, sys.argv[-3])
from mathutils import Vector, Matrix, noise
from blendkit import Builder, material, export
logo, outdir = sys.argv[-2], sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)
random.seed(5)

# ---- easel and canvas: front toward Blender -y (the engine's +z) ----
mats = {"Wood": material("Wood", (0.30, 0.17, 0.09)), "Canvas": material("Canvas", (1, 1, 1), logo),
        "CanvasSide": material("CanvasSide", (0.80, 0.76, 0.68))}
B = Builder(mats); lean = 0.13
for sx in (-1, 1): B.beam((sx*0.40, 0.0, 0.0), (sx*0.09, 1.80*lean, 1.80), 0.055, 0.04, "Wood", 0.012)
B.beam((0, 0.0, 0.30), (0, 1.98*lean, 2.0), 0.055, 0.04, "Wood", 0.012)
B.beam((0, 0.78, 0.0), (0, 0.26, 1.62), 0.05, 0.035, "Wood", 0.012)
B.beam((-0.34, 0.45*lean, 0.45), (0.34, 0.45*lean, 0.45), 0.045, 0.03, "Wood", 0.01)
B.beam((-0.44, 0.76*lean - 0.05, 0.76), (0.44, 0.76*lean - 0.05, 0.76), 0.08, 0.045, "Wood", 0.014)
B.beam((-0.13, 1.60*lean - 0.05, 1.60), (0.13, 1.60*lean - 0.05, 1.60), 0.07, 0.04, "Wood", 0.014)
easel = B.finish("Easel", mats, wobble=0.012, wobble_scale=2.5)
# the canvas: its front face carries the picture
C = Builder(mats); p = bmesh.new(); bmesh.ops.create_cube(p, size=1.0)
cw, ch, ct = 0.62, 0.82, 0.03
for v in p.verts: v.co = Vector((v.co.x*cw, v.co.y*ct, (v.co.z + 0.5)*ch))
bmesh.ops.bevel(p, geom=p.edges[:] + p.verts[:], offset=0.008, segments=2, affect='EDGES', profile=0.5)
p.normal_update(); uv = p.loops.layers.uv.new()
for f in p.faces:
    front = f.normal.y < -0.9
    f.material_index = 0 if front else 1
    for l in f.loops:
        c = l.vert.co
        if front:
            l[uv].uv = (c.x/cw + 0.5, c.z/ch)
        elif abs(f.normal.x) > 0.5:   # the left and right sides: along the height, across the thickness
            l[uv].uv = (c.z, c.y/ct + 0.5)
        elif abs(f.normal.z) > 0.5:   # the top and bottom
            l[uv].uv = (c.x, c.y/ct + 0.5)
        else:                         # the back
            l[uv].uv = (c.x, c.z/ch)
me = bpy.data.meshes.new("CanvasMesh"); p.to_mesh(me); p.free()
me.materials.append(mats["Canvas"]); me.materials.append(mats["CanvasSide"])
canvas = bpy.data.objects.new("Canvas", me); bpy.context.collection.objects.link(canvas)
canvas.matrix_world = Matrix.Translation((0, 0.79*lean - 0.075, 0.79)) @ Matrix.Rotation(-math.atan(lean), 4, 'X')
export([easel, canvas], f"{outdir}/easel.glb", 'JPEG')

# ---- a pot of paint, turned like a vase: origin at the centre of its bottom ----
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
mats = {"Tin": material("Tin", (0.55, 0.56, 0.60)), "Label": material("Label", (0.86, 0.82, 0.74)),
        "Paint": material("Paint", (1, 1, 1))}
P = Builder(mats)
# the tin, from the foot up over the rolled lip and down the inside
P.lathe([(0.0, 0.0), (0.066, 0.0), (0.078, 0.006), (0.083, 0.02), (0.086, 0.04)], "Tin", 28)
P.lathe([(0.0875, 0.04), (0.089, 0.075), (0.0905, 0.115)], "Label", 28)
P.lathe([(0.086, 0.115), (0.091, 0.135), (0.094, 0.148), (0.101, 0.152), (0.104, 0.161), (0.1, 0.169),
         (0.092, 0.17), (0.087, 0.162), (0.085, 0.14)], "Tin", 28)
# the paint inside, a little domed
P.lathe([(0.0855, 0.141), (0.07, 0.145), (0.04, 0.148), (0.0, 0.149)], "Paint", 28)
pot = P.finish("PaintPot", mats, wobble=0.0035, wobble_scale=14)
# the handle: half a ring over the pot
bpy.ops.mesh.primitive_torus_add(major_radius=0.096, minor_radius=0.005, major_segments=24, minor_segments=6, location=(0, 0, 0))
h = bpy.context.active_object; h.name = "Handle"
hb = bmesh.new(); hb.from_mesh(h.data)
bmesh.ops.delete(hb, geom=[v for v in hb.verts if v.co.y < -0.005], context='VERTS')
hb.to_mesh(h.data); hb.free(); h.data.materials.append(mats["Tin"])
h.rotation_euler = (math.pi/2, 0, math.radians(30)); h.location = (0, 0, 0.15)
export([pot, h], f"{outdir}/paint_pot.glb")

# ---- the spill: a thick puddle with a rounded edge, spreading along +x from the pot's mouth ----
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
mats = {"Paint": material("Paint", (1, 1, 1))}
Q = Builder(mats)
def blob(cx, cy, rx, ry, n, wob, height, seed):
    p = bmesh.new(); ring = []
    for i in range(n):
        a = 2*math.pi*i/n
        k = 1 + wob*noise.noise(Vector((math.cos(a)*1.6 + seed, math.sin(a)*1.6, seed)))
        ring.append(p.verts.new((cx + math.cos(a)*rx*k, cy + math.sin(a)*ry*k, 0)))
    f = p.faces.new(ring)
    r = bmesh.ops.extrude_face_region(p, geom=[f])
    top = [e for e in r['geom'] if isinstance(e, bmesh.types.BMVert)]
    for v in top: v.co.z = height
    bmesh.ops.bevel(p, geom=[e for e in p.edges if all(v.co.z > height*0.5 for v in e.verts)], offset=height*0.9, segments=3, affect='EDGES', profile=0.5)
    bmesh.ops.triangulate(p, faces=[f for f in p.faces if len(f.verts) > 4])
    bmesh.ops.recalc_face_normals(p, faces=p.faces[:])
    Q.append(p, "Paint")
blob(0.15, 0.0, 0.29, 0.18, 56, 0.35, 0.012, 1.0)
blob(0.45, 0.11, 0.07, 0.05, 24, 0.3, 0.009, 3.0)
blob(0.49, -0.15, 0.035, 0.03, 16, 0.3, 0.007, 4.0)
blob(0.58, 0.03, 0.022, 0.02, 14, 0.2, 0.006, 5.0)
puddle = Q.finish("Puddle", mats, smooth=True)
export([puddle], f"{outdir}/paint_puddle.glb")
