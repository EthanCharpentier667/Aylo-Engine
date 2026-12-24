# Splats of paint a brush leaves on the floor or a wall: a flat blob with spiky lobes and droplets thrown around it,
# lying on the XY plane (Blender), its top up: the engine's floor (Y up). About 0.4 m across; three variants.
import bpy, bmesh, sys, math, random
sys.path.insert(0, sys.argv[-2])
from mathutils import Vector, noise
from blendkit import Builder, material, export
outdir = sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)

def blob(B, cx, cy, r, n, lobes, spike, height, seed):
    p = bmesh.new(); ring = []
    for i in range(n):
        a = 2 * math.pi * i / n
        k = 1 + 0.25 * noise.noise(Vector((math.cos(a) * 1.6 + seed, math.sin(a) * 1.6, seed)))
        k += spike * max(0.0, math.sin(a * lobes + seed * 3.1)) ** 6     # pointed lobes: the splash
        ring.append(p.verts.new((cx + math.cos(a) * r * k, cy + math.sin(a) * r * k, 0)))
    f = p.faces.new(ring)
    res = bmesh.ops.extrude_face_region(p, geom=[f])
    for v in [e for e in res['geom'] if isinstance(e, bmesh.types.BMVert)]:
        v.co.z = height
    bmesh.ops.bevel(p, geom=[e for e in p.edges if all(v.co.z > height * 0.5 for v in e.verts)], offset=height * 0.8,
                    segments=2, affect='EDGES', profile=0.5)
    bmesh.ops.triangulate(p, faces=[f for f in p.faces if len(f.verts) > 4])
    bmesh.ops.recalc_face_normals(p, faces=p.faces[:])
    B.append(p, "Paint")

for variant in range(3):
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    random.seed(11 + variant)
    mats = {"Paint": material("Paint", (1, 1, 1))}
    B = Builder(mats)
    blob(B, 0, 0, 0.12, 72, random.choice((5, 6, 7)), 0.9, 0.006, variant * 2.3 + 1)
    for d in range(random.randint(7, 11)):
        a = random.uniform(0, 2 * math.pi); dist = random.uniform(0.2, 0.34)
        s = random.uniform(0.008, 0.024) * (1.2 - dist * 1.5)
        blob(B, math.cos(a) * dist, math.sin(a) * dist, max(s, 0.006), 14, 3, 0.2, 0.004, d + variant * 10)
    o = B.finish(f"Splat{variant}", mats, smooth=True)
    export([o], f"{outdir}/splat_{variant}.glb")
