# Bakes the atelier's plaster into one tileable RGBA image, so the walls and the ceiling read one texture instead of
# computing noise for every pixel:
#   R  the large stains      (the shader's smoothstep(-0.1, 0.25, fbm(p, 4, 0.55, 2.1)))
#   G  the lighter dabs      (smoothstep(0.35, 0.5, fbm(p * 3.1, 3, 0.5, 2.0)))
#   B  the brush strokes: one random value per stroke, flat over it, that the shader turns into the stroke's tilt
# Usage: Blender -b --python plaster_tex.py -- <out.png> [size] [tile metres]
import sys

import bpy
import numpy as np

argv = sys.argv[sys.argv.index("--") + 1:]
out = argv[0]
size = int(argv[1]) if len(argv) > 1 else 1024
tile = float(argv[2]) if len(argv) > 2 else 8.0
rng = np.random.default_rng(11)

ys, xs = np.mgrid[0:size, 0:size].astype(np.float64) / size  # 0..1 over the tile


def lattice_noise(period, seed):
    """Value noise in -1..1 with `period` cells across the tile, repeating at its edges."""
    grid = np.random.default_rng(seed).uniform(-1, 1, (period, period))
    u, v = xs * period, ys * period
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = u - i, v - j
    fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
    i0, j0, i1, j1 = i % period, j % period, (i + 1) % period, (j + 1) % period
    a = grid[j0, i0] * (1 - fu) + grid[j0, i1] * fu
    b = grid[j1, i0] * (1 - fu) + grid[j1, i1] * fu
    return a * (1 - fv) + b * fv


def fbm(base_period, octaves, gain, seed):
    total, amplitude, weight = 0.0, 1.0, 0.0
    for octave in range(octaves):
        total = total + amplitude * lattice_noise(base_period * 2 ** octave, seed + octave)
        weight += amplitude
        amplitude *= gain
    value = total / weight
    return value / (value.std() * 4.0)  # spread as the engine's Perlin fbm, about -0.25..0.25 for one deviation


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


# The shader's patchScale was 0.55 per metre: base features about 1.8 m.
base = max(1, round(tile * 0.55))
stains = smoothstep(-0.1, 0.25, fbm(base, 4, 0.55, 100))
dabs = smoothstep(0.35, 0.5, fbm(round(base * 3.1), 3, 0.5, 200))

# The strokes: Voronoi cells about 0.45 m wide, their boundaries wobbled by a noise, each with one flat tilt.
cells = max(2, round(tile / 0.45))
points = rng.uniform(0, 1, (cells, cells, 2))
tilts = rng.uniform(0.02, 0.98, (cells, cells))
wob = 0.35 / cells
u = xs * cells + fbm(round(tile * 1.2), 2, 0.5, 300) * wob * cells * 4
v = ys * cells + fbm(round(tile * 1.2), 2, 0.5, 400) * wob * cells * 4
ci, cj = np.floor(u).astype(int), np.floor(v).astype(int)
best = np.full(u.shape, 1e9)
tilt = np.zeros(u.shape)
for dj in (-1, 0, 1):
    for di in (-1, 0, 1):
        ni, nj = ci + di, cj + dj
        p = points[nj % cells, ni % cells]
        d = (ni + p[..., 0] - u) ** 2 + (nj + p[..., 1] - v) ** 2
        closer = d < best
        best = np.where(closer, d, best)
        tilt = np.where(closer, tilts[nj % cells, ni % cells], tilt)

rgba = np.stack([stains, dabs, tilt, np.ones_like(tilt)], axis=-1).astype(np.float32)
image = bpy.data.images.new("plaster", size, size, alpha=False)
image.colorspace_settings.name = "Non-Color"
image.pixels.foreach_set(rgba[::-1].ravel())  # Blender's rows start at the bottom
image.filepath_raw = out
image.file_format = "PNG"
image.save()
print("saved", out, size, "tile", tile, "m")
