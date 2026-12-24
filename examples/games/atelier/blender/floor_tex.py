# Bakes the noise of the atelier's floor into one tileable RGB image, so the floor reads one texture instead of computing
# noise for every pixel (the planks and their joints stay in the shader: cheap, and sharp at any distance):
#   R  a 4-octave fBm, 0.5 + 0.5 * value, over `period` noise units across the image (the wood grain)
#   G  a 2-octave fBm the same way (the joints' wobble)
#   B  the brush strokes: one random value per stroke, flat over it, over `tile` metres across the image
# Usage: Blender -b --python floor_tex.py -- <out.png> [size] [period] [tile metres]
import sys

import bpy
import numpy as np

argv = sys.argv[sys.argv.index("--") + 1:]
out = argv[0]
size = int(argv[1]) if len(argv) > 1 else 1024
period = int(argv[2]) if len(argv) > 2 else 8
tile = float(argv[3]) if len(argv) > 3 else 8.0
rng = np.random.default_rng(23)

ys, xs = np.mgrid[0:size, 0:size].astype(np.float64) / size


def lattice_noise(cells, seed):
    grid = np.random.default_rng(seed).uniform(-1, 1, (cells, cells))
    u, v = xs * cells, ys * cells
    i, j = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = u - i, v - j
    fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
    i0, j0, i1, j1 = i % cells, j % cells, (i + 1) % cells, (j + 1) % cells
    a = grid[j0, i0] * (1 - fu) + grid[j0, i1] * fu
    b = grid[j1, i0] * (1 - fu) + grid[j1, i1] * fu
    return a * (1 - fv) + b * fv


def fbm(cells, octaves, seed):
    total, amplitude, weight = 0.0, 1.0, 0.0
    for octave in range(octaves):
        total = total + amplitude * lattice_noise(cells * 2 ** octave, seed + octave)
        weight += amplitude
        amplitude *= 0.5
    value = total / weight
    return value / (value.std() * 4.0)  # spread as the engine's Perlin fbm


grain = np.clip(0.5 + 0.5 * fbm(period, 4, 10), 0, 1)
wobble = np.clip(0.5 + 0.5 * fbm(period, 2, 20), 0, 1)

cells = max(2, round(tile / 0.45))
points = rng.uniform(0, 1, (cells, cells, 2))
ids = rng.uniform(0.02, 0.98, (cells, cells))
u = xs * cells + fbm(round(tile * 1.2), 2, 30) * 1.4
v = ys * cells + fbm(round(tile * 1.2), 2, 40) * 1.4
ci, cj = np.floor(u).astype(int), np.floor(v).astype(int)
best = np.full(u.shape, 1e9)
stroke = np.zeros(u.shape)
for dj in (-1, 0, 1):
    for di in (-1, 0, 1):
        ni, nj = ci + di, cj + dj
        p = points[nj % cells, ni % cells]
        d = (ni + p[..., 0] - u) ** 2 + (nj + p[..., 1] - v) ** 2
        closer = d < best
        best = np.where(closer, d, best)
        stroke = np.where(closer, ids[nj % cells, ni % cells], stroke)

rgba = np.stack([grain, wobble, stroke, np.ones_like(stroke)], axis=-1).astype(np.float32)
image = bpy.data.images.new("floor", size, size, alpha=False)
image.colorspace_settings.name = "Non-Color"
image.pixels.foreach_set(rgba[::-1].ravel())
image.filepath_raw = out
image.file_format = "PNG"
image.save()
print("saved", out, size, "period", period, "tile", tile, "m")
