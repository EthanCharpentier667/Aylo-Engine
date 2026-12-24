import bpy, bmesh, sys, math, random
sys.path.insert(0, sys.argv[-2])
from mathutils import Vector, Matrix
from blendkit import Builder, material, export
outdir = sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)
UP = Vector((0, 0, 1))

def mats():
    return {"Pot": material("Pot", (0.55, 0.2, 0.1)), "Soil": material("Soil", (0.08, 0.05, 0.03)),
            "Stem": material("Stem", (0.2, 0.3, 0.08)), "Leaf": material("Leaf", (0.2, 0.4, 0.1)),
            "Rope": material("Rope", (0.5, 0.4, 0.28))}

def tube(B, points, radius, slot, sides=5, taper=0.5):
    p = bmesh.new(); rings = []
    for i, c in enumerate(points):
        t = i / (len(points) - 1)
        d = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        a = d.cross(UP if abs(d.dot(UP)) < 0.95 else Vector((1, 0, 0))).normalized(); b = d.cross(a)
        r = radius * (1 - taper * t)
        rings.append([p.verts.new(c + (a * math.cos(2 * math.pi * k / sides) + b * math.sin(2 * math.pi * k / sides)) * r) for k in range(sides)])
    for i in range(len(rings) - 1):
        for k in range(sides):
            j = (k + 1) % sides
            p.faces.new([rings[i][k], rings[i][j], rings[i + 1][j], rings[i + 1][k]])
    B.append(p, slot)

def bezier(a, b, c, n=8):
    return [a * (1 - t) ** 2 + b * 2 * t * (1 - t) + c * t * t for t in (i / (n - 1) for i in range(n))]

def leaf(B, base, yaw, pitch, droop, length, width, shape=0.7, fold=0.25, rows=8):
    """A leaf from base: yaw around Z, pitch up from horizontal, bending down by droop (radians) toward its tip."""
    p = bmesh.new(); uv = p.loops.layers.uv.new()
    fwd = Vector((math.cos(yaw), math.sin(yaw), 0)); side = UP.cross(fwd).normalized()
    pos = Vector(base); grid = []
    for r in range(rows + 1):
        t = r / rows
        a = pitch - droop * t * t
        tangent = fwd * math.cos(a) + UP * math.sin(a)
        normal = side.cross(tangent).normalized() * -1
        if r > 0: pos = pos + tangent * (length / rows)
        prof = math.sin(math.pi * (t ** shape)) if t < 1 else 0.0
        row = []
        for c, v in enumerate((-1.0, -0.5, 0.0, 0.5, 1.0)):
            w = v * width * 0.5 * prof
            row.append((pos + side * w + normal * (-abs(v) * fold * width * 0.5 * prof), (t, v * 0.5 + 0.5)))
        grid.append(row)
    verts = [[p.verts.new(co) for co, _ in row] for row in grid]
    for r in range(rows):
        for c in range(4):
            f = p.faces.new([verts[r][c], verts[r][c + 1], verts[r + 1][c + 1], verts[r + 1][c]])
            for l, (rr, cc) in zip(f.loops, ((r, c), (r, c + 1), (r + 1, c + 1), (r + 1, c))):
                l[uv].uv = grid[rr][cc][1]
    bmesh.ops.remove_doubles(p, verts=p.verts[:], dist=1e-5)
    B.append(p, "Leaf")
    return pos

def terracotta(B, r_bottom, r_top, h, rim=0.025):
    B.lathe([(0.0, 0.0), (r_bottom - 0.01, 0.0), (r_bottom, 0.01), (r_top - 0.01, h - rim), (r_top + 0.012, h - rim + 0.004),
             (r_top + 0.016, h - 0.006), (r_top + 0.008, h), (r_top - 0.012, h), (r_top - 0.016, h - rim * 1.2)], "Pot", 28)
    B.disc(r_top - 0.016, h - rim * 1.2, "Soil", 24, 0.05)

# ---- the big plant: broad leaves on long stems, a terracotta pot 40 cm high ----
random.seed(11)
M = mats(); B = Builder(M)
terracotta(B, 0.15, 0.2, 0.4)
soil = 0.37
for i in range(34):
    yaw = i * 2.4 + random.uniform(-0.3, 0.3)
    out = Vector((math.cos(yaw), math.sin(yaw), 0))
    k = i / 33
    h = 0.5 + 0.9 * k + random.uniform(-0.1, 0.1); reach = 0.45 - 0.3 * k + random.uniform(-0.05, 0.05)
    start = Vector((0, 0, soil)) + out * random.uniform(0.0, 0.06)
    tip = Vector((0, 0, h)) + out * reach
    tube(B, bezier(start, start + UP * (h - soil) * 0.7, tip, 9), 0.008, "Stem", 5, 0.4)
    leaf(B, tip, yaw + random.uniform(-0.3, 0.3), random.uniform(0.2, 0.6) + 0.3 * k, random.uniform(1.3, 2.1),
         random.uniform(0.34, 0.5), random.uniform(0.24, 0.34), 0.55, 0.3)
big = B.finish("PlantBig", M, wobble=0.006, wobble_scale=5)
export([big], f"{outdir}/plant_big.glb")

# ---- the hanging plant: a pot on three ropes, stems trailing with small heart leaves ----
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
random.seed(4)
M = mats(); B = Builder(M)
terracotta(B, 0.09, 0.13, 0.16, 0.02)
hook = Vector((0, 0, 0.95))
for k in range(3):
    a = 2 * math.pi * k / 3; rim = Vector((math.cos(a) * 0.14, math.sin(a) * 0.14, 0.15))
    tube(B, [rim, hook], 0.004, "Rope", 4, 0.0)
for s in range(11):
    a = s * 0.6 + random.uniform(-0.2, 0.2); out = Vector((math.cos(a), math.sin(a), 0))
    L = random.uniform(0.5, 1.25)
    start = Vector((0, 0, 0.15)) + out * 0.11
    pts = []
    for i in range(14):
        t = i / 13
        sway = Vector((math.sin(t * 3 + s), math.cos(t * 2.3 + s), 0)) * 0.04 * t
        pts.append(start + out * (0.08 * math.sin(t * math.pi * 0.5) + 0.06) + UP * (0.04 - L * t * t * 0.9 - L * 0.1 * t) + sway)
    tube(B, pts, 0.004, "Stem", 4, 0.3)
    for i in range(2, 14, 1):
        t = i / 13; side = 1 if i % 2 else -1
        yaw = a + side * random.uniform(0.6, 1.4)
        leaf(B, pts[i], yaw, random.uniform(-0.2, 0.4), random.uniform(0.6, 1.2),
             random.uniform(0.09, 0.13) * (1.1 - 0.4 * t), random.uniform(0.075, 0.1) * (1.1 - 0.4 * t), 0.45, 0.2, 5)
hanging = B.finish("PlantHanging", M, wobble=0.004, wobble_scale=6)
export([hanging], f"{outdir}/plant_hanging.glb")

# ---- a small plant for the window sill: round leaves on thin stems ----
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
random.seed(8)
M = mats(); B = Builder(M)
terracotta(B, 0.05, 0.07, 0.11, 0.016)
for i in range(17):
    yaw = i * 2.4; out = Vector((math.cos(yaw), math.sin(yaw), 0))
    tip = Vector((0, 0, random.uniform(0.17, 0.3))) + out * random.uniform(0.03, 0.12)
    tube(B, bezier(Vector((0, 0, 0.1)), Vector((0, 0, tip.z)), tip, 6), 0.003, "Stem", 4, 0.3)
    leaf(B, tip, yaw, random.uniform(0.1, 0.5), random.uniform(0.3, 0.8), random.uniform(0.06, 0.08),
         random.uniform(0.06, 0.075), 0.5, 0.15, 6)
small = B.finish("PlantSmall", M, wobble=0.002, wobble_scale=10)
export([small], f"{outdir}/plant_small.glb")

# ---- a flowering plant: a bushy pot with clusters of blossoms, red or blue (the material decides) ----
for o in list(bpy.data.objects): bpy.data.objects.remove(o)
random.seed(21)
M = mats(); M["Flower"] = material("Flower", (0.9, 0.3, 0.25)); B = Builder(M)
terracotta(B, 0.07, 0.1, 0.15, 0.02)
for i in range(22):
    yaw = i * 2.4; out = Vector((math.cos(yaw), math.sin(yaw), 0))
    tip = Vector((0, 0, random.uniform(0.18, 0.3))) + out * random.uniform(0.05, 0.17)
    tube(B, bezier(Vector((0, 0, 0.14)), Vector((0, 0, tip.z)), tip, 6), 0.003, "Stem", 4, 0.3)
    leaf(B, tip, yaw, random.uniform(0.0, 0.4), random.uniform(0.4, 0.9), random.uniform(0.07, 0.1),
         random.uniform(0.07, 0.09), 0.5, 0.15, 6)
for c in range(7):
    yaw = c * 2.6; out = Vector((math.cos(yaw), math.sin(yaw), 0))
    top = Vector((0, 0, random.uniform(0.34, 0.44))) + out * random.uniform(0.0, 0.12)
    tube(B, bezier(Vector((0, 0, 0.14)), Vector((0, 0, top.z * 0.8)), top, 6), 0.0025, "Stem", 4, 0.2)
    for f in range(9):
        q = bmesh.new(); r = random.uniform(0.014, 0.02)
        bmesh.ops.create_icosphere(q, subdivisions=1, radius=r)
        offset = Vector((random.uniform(-1, 1), random.uniform(-1, 1), random.uniform(-0.3, 0.8))).normalized() * 0.03
        for v in q.verts: v.co = Vector((v.co.x, v.co.y, v.co.z * 0.7)) + top + offset
        B.append(q, "Flower")
flowers = B.finish("PlantFlowers", M, wobble=0.002, wobble_scale=10)
export([flowers], f"{outdir}/plant_flowers.glb")
