import bpy, bmesh, sys, math, numpy as np
sys.path.insert(0, sys.argv[-3])
from mathutils import Vector
from blendkit import material, export
scratch, outdir = sys.argv[-2], sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)

# ---------- the landscape, painted then blurred as if out of focus ----------
W, H = 1600, 800
y, x = np.mgrid[0:H, 0:W].astype(np.float32)
rng = np.random.default_rng(3)
def vnoise(scale, seed, axis=None):
    r = np.random.default_rng(seed); g = r.random((H // scale + 3, W // scale + 3)).astype(np.float32)
    gy, gx = y / scale, x / scale; iy, ix = gy.astype(int), gx.astype(int); fy, fx = gy - iy, gx - ix
    fy = fy * fy * (3 - 2 * fy); fx = fx * fx * (3 - 2 * fx)
    return (g[iy, ix] * (1 - fx) + g[iy, ix + 1] * fx) * (1 - fy) + (g[iy + 1, ix] * (1 - fx) + g[iy + 1, ix + 1] * fx) * fy
def ridge(base, amp, scale, seed):
    """A skyline: the row (from the top) where land starts, for each column."""
    r = np.random.default_rng(seed); n = W // scale + 3
    pts = r.random(n).astype(np.float32)
    xs = np.arange(W) / scale; i = xs.astype(int); f = xs - i; f = f * f * (3 - 2 * f)
    line = pts[i] * (1 - f) + pts[i + 1] * f
    return base - amp * line
def c(r, g, b): return np.array((r, g, b), np.float32) / 255.0
img = np.zeros((H, W, 3), np.float32)
# the sky: warm at the horizon, pale blue up high, brighter toward the sun (upper left)
t = (y / (H * 0.62))[..., None]
sky = c(250, 190, 120) * (t) + c(160, 190, 225) * (1 - t)
glow = np.exp(-(((x - W * 0.25) / (W * 0.35)) ** 2 + ((y - H * 0.1) / (H * 0.45)) ** 2))[..., None]
sky = sky + c(255, 200, 130) * glow * 0.22
clouds = np.clip((vnoise(120, 1) * 0.6 + vnoise(40, 2) * 0.4 - 0.55) * 3, 0, 1)[..., None] * (1 - t * 0.7)
img[:] = sky * (1 - clouds * 0.5) + c(255, 236, 214) * clouds * 0.5
def layer(top, colour_top, colour_bottom, texture=0.08, seed=0):
    mask = (y >= top[None, :]).astype(np.float32)[..., None]
    depth = np.clip((y - top[None, :]) / (H * 0.25), 0, 1)[..., None]
    col = colour_top * (1 - depth) + colour_bottom * depth
    col = col * (1 + (vnoise(18, seed + 10)[..., None] - 0.5) * texture * 2)
    img[:] = img * (1 - mask) + col * mask
horizon = H * 0.66
layer(ridge(horizon - 10, H * 0.22, 260, 5), c(176, 160, 190), c(200, 170, 165), 0.05, 1)        # far mountains, hazy
layer(ridge(horizon + 15, H * 0.1, 140, 6), c(150, 150, 110), c(175, 150, 95), 0.08, 2)          # hills, sunlit
layer(ridge(horizon + 60, H * 0.05, 90, 7), c(120, 135, 70), c(150, 140, 70), 0.1, 3)            # fields
# a line of round trees: crowns that overlap, darker underneath
for k in range(70):
    cx = rng.uniform(-40, W + 40); r = rng.uniform(28, 60); cy = horizon + rng.uniform(25, 75)
    inside = (((x - cx) / r) ** 2 + ((y - cy) / (r * 1.1)) ** 2) < 1.0
    shade = np.clip((y - (cy - r)) / (2.2 * r), 0, 1)[..., None]
    lit = np.clip(1 - ((x - cx + r * 0.4) ** 2 + (y - cy + r * 0.5) ** 2) / (r * r * 1.2), 0, 1)[..., None]
    col = c(92, 120, 60) * (1 - shade) + c(48, 72, 42) * shade + c(60, 50, 10) * lit * 0.5
    col = col * (1 + (vnoise(14, 30 + k)[..., None] - 0.5) * 0.25)
    m = inside[..., None].astype(np.float32)
    img[:] = img * (1 - m) + col * m
layer(ridge(H * 0.9, H * 0.05, 70, 8), c(95, 115, 55), c(70, 90, 45), 0.12, 5)                 # the near meadow
# out of focus: a wide gaussian blur
def blur(a, sigma):
    k = np.exp(-0.5 * (np.arange(-3 * sigma, 3 * sigma + 1) / sigma) ** 2); k /= k.sum()
    for axis in (0, 1):
        a = np.apply_along_axis(lambda m: np.convolve(np.pad(m, len(k) // 2, mode='edge'), k, mode='valid'), axis, a)
    return a
for ch in range(3): img[..., ch] = blur(img[..., ch], 9)
img = np.clip(img, 0, 1)
im = bpy.data.images.new("landscape", W, H, alpha=False)
im.pixels.foreach_set(np.concatenate([img[::-1], np.ones((H, W, 1), np.float32)], axis=2).ravel())
path = f"{scratch}/landscape.png"; im.filepath_raw = path; im.file_format = 'PNG'; im.save()

# the plane it is painted on: 18 by 9 metres, 11 metres beyond the back wall's window, facing the room.
# (Blender: the room's back wall is at y = 4.5; the engine's z = -Blender y.)
land = material("Landscape", (1, 1, 1), path)
bm = bmesh.new(); uv = bm.loops.layers.uv.new()
x0, x1, z0, z1, yy = -10.0, 8.0, -1.0, 8.0, 15.5
vs = [bm.verts.new(p) for p in ((x0, yy, z0), (x1, yy, z0), (x1, yy, z1), (x0, yy, z1))]
f = bm.faces.new(vs); f.normal_update()
if f.normal.y > 0: f.normal_flip()
for l in f.loops: l[uv].uv = ((l.vert.co.x - x0) / (x1 - x0), (l.vert.co.z - z0) / (z1 - z0))
me = bpy.data.meshes.new("Landscape"); bm.to_mesh(me); bm.free(); me.materials.append(land)
o = bpy.data.objects.new("Landscape", me); bpy.context.collection.objects.link(o)
export([o], f"{outdir}/landscape.glb", 'JPEG')

# ---------- the sunbeam: the window's opening pushed along the sun's light down to the floor ----------
# The sun's light in the engine goes along (0.35, -0.62, 1.0) (scripts/client/lights.luau); in Blender that is
# (0.35, -1.0, -0.62). The opening: x from -2.7 to -0.9, z from 1 to 3, in the frame at y = 4.61.
for ob in list(bpy.data.objects): bpy.data.objects.remove(ob)
d = Vector((0.35, -1.0, -0.62))
corners = [Vector((-2.7, 4.61, 1.0)), Vector((-0.9, 4.61, 1.0)), Vector((-0.9, 4.61, 3.0)), Vector((-2.7, 4.61, 3.0))]
ends = [p + d * (p.z / 0.62) for p in corners]
bm = bmesh.new(); uv = bm.loops.layers.uv.new(); rows = 6
for i in range(4):
    j = (i + 1) % 4
    grid = []
    for r in range(rows + 1):
        t = r / rows
        grid.append((bm.verts.new(corners[i].lerp(ends[i], t)), bm.verts.new(corners[j].lerp(ends[j], t)), t))
    for r in range(rows):
        a, b, ta = grid[r]; c2, d2, tb = grid[r + 1]
        f = bm.faces.new([a, b, d2, c2])
        for l, u in zip(f.loops, ((ta, 0.0), (ta, 1.0), (tb, 1.0), (tb, 0.0))): l[uv].uv = u
beam = material("Sunbeam", (1, 0.8, 0.5))
me = bpy.data.meshes.new("Sunbeam"); bm.to_mesh(me); bm.free(); me.materials.append(beam)
o = bpy.data.objects.new("Sunbeam", me); bpy.context.collection.objects.link(o)
export([o], f"{outdir}/sunbeam.glb")
