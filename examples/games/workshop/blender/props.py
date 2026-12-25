# The workshop's props: what falls, rolls, swings and slides. Each is modelled around the centre of its body, where the
# physics turns it (the pots of paint are the Atelier's).
# blender -b --python props.py -- <game/assets/models>
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import Kit, empty_scene

out = sys.argv[-1]
empty_scene()
def path(name): return os.path.join(out, name + ".glb")

# ---- a crate, 0.45 m: boards inside a frame ----
k = Kit("Wood", "Coat"); h, w = 0.225, 0.05
for i in range(3):
    a, b = -h + 0.02 + i * 0.137, -h + 0.02 + (i + 1) * 0.137 - 0.006
    k.box((-h + 0.02, a, -h + 0.018), (h - 0.02, b, h - 0.018), "Wood", 0.006)
    k.box((-h + 0.018, a, -h + 0.02), (h - 0.018, b, h - 0.02), "Wood", 0.006)
k.box((-h + 0.02, -h + 0.012, -h + 0.02), (h - 0.02, h - 0.012, h - 0.02), "Wood", 0.006)
for s in (-1, 1):
    for t in (-1, 1):
        def edge(c): return sorted((c * h, c * (h - w)))
        (p0, p1), (q0, q1) = edge(s), edge(t)
        k.box((-h, p0, q0), (h, p1, q1), "Coat", 0.01)
        k.box((p0, -h, q0), (p1, h, q1), "Coat", 0.01)
        k.box((p0, q0, -h), (p1, q1, h), "Coat", 0.01)
k.save(path("crate"), wobble=0.004, wobble_scale=6)

# ---- a stool, 0.46 m high: a seat and four legs, five shapes in one body; its centre is under the seat ----
k = Kit("Seat", "Legs"); top = 0.23
k.lathe([(0, top - 0.055), (0.17, top - 0.055), (0.195, top - 0.045), (0.2, top - 0.025), (0.19, top - 0.004), (0.16, top), (0, top)], "Seat", 28)
for x in (-1, 1):
    for z in (-1, 1): k.beam((x * 0.12, top - 0.05, z * 0.12), (x * 0.135, -0.23, z * 0.135), 0.045, 0.045, "Legs", 0.01)
    k.beam((x * 0.128, -0.06, -0.128), (x * 0.128, -0.06, 0.128), 0.025, 0.025, "Legs", 0.006)
    k.beam((-0.13, -0.1, x * 0.13), (0.13, -0.1, x * 0.13), 0.025, 0.025, "Legs", 0.006)
k.save(path("stool"), wobble=0.004, wobble_scale=6)

# ---- a domino ----
k = Kit("Wood"); k.box((-0.04, -0.35, -0.17), (0.04, 0.35, 0.17), "Wood", 0.012); k.save(path("domino"), wobble=0.003, wobble_scale=6)

# ---- a plank of the bridge, with its length of rope: under its ends, up to the hand, and along ----
k = Kit("Wood", "Rope"); pitch = 0.405
k.box((-0.185, -0.03, -0.65), (0.185, 0.03, 0.65), "Wood", 0.014)
for z in (-0.7, 0.7):
    k.beam((-pitch / 2 - 0.02, 0, z), (pitch / 2 + 0.02, 0, z), 0.035, 0.035, "Rope", 0.012)
    k.beam((0, 0, z), (0, 0.8, z), 0.02, 0.02, "Rope", 0.008)
    k.beam((-pitch / 2 - 0.03, 0.8, z), (pitch / 2 + 0.03, 0.8, z), 0.035, 0.035, "Rope", 0.012)
k.box((-0.05, -0.045, -0.72), (0.05, 0.0, 0.72), "Wood", 0.01)
k.save(path("plank"), wobble=0.004, wobble_scale=5)

# ---- the gate: upright boards, two rails and a brace ----
k = Kit("Coat", "Wood"); w, h = 1.18, 2.04
for i in range(5):
    x = -w / 2 + i * w / 5
    k.box((x + 0.004, -h / 2, -0.025), (x + w / 5 - 0.004, h / 2 - 0.03 * ((i * 3) % 2), 0.025), "Coat", 0.01)
for y in (-0.72, 0.72): k.box((-w / 2 + 0.03, y - 0.07, 0.02), (w / 2 - 0.03, y + 0.07, 0.05), "Wood", 0.01)
k.beam((-w / 2 + 0.1, -0.66, 0.035), (w / 2 - 0.1, 0.66, 0.035), 0.1, 0.028, "Wood", 0.008)
k.save(path("gate"), wobble=0.006, wobble_scale=4)

# ---- the lift: a tray of planks on two beams ----
k = Kit("Wood", "Coat"); lx, lz = 0.85, 1.05
for i in range(6):
    x = -lx + i * lx / 3
    k.box((x + 0.005, -0.02, -lz), (x + lx / 3 - 0.005, 0.06, lz), "Wood", 0.012)
for z in (-0.95, 0.95): k.box((-lx, -0.06, z - 0.08), (lx, -0.015, z + 0.08), "Coat", 0.012)
k.save(path("lift"), wobble=0.005, wobble_scale=4)

# ---- a lamp on its cord: the centre of its body is the bulb, 1.5 m under the beam ----
k = Kit("Shade", "Cord", "Bulb")
k.lathe([(0.24, -0.06), (0.235, -0.03), (0.12, 0.1), (0.05, 0.15), (0.045, 0.2), (0, 0.2)], "Shade", 28)
k.lathe([(0, 0.18), (0.04, 0.17), (0.045, 0.13), (0.112, 0.085), (0.225, -0.035), (0.24, -0.06)][::-1], "Shade", 28)
k.beam((0, 0.19, 0), (0, 1.5, 0), 0.022, 0.022, "Cord", 0.008)
k.lathe([(0, -0.07), (0.04, -0.06), (0.066, -0.02), (0.06, 0.025), (0.035, 0.07), (0.03, 0.13)], "Bulb", 18)
k.save(path("lamp"))

# ---- a ball of paint ----
k = Kit("Paint"); n = 14
k.lathe([(0.12 * math.sin(math.pi * i / n), -0.12 * math.cos(math.pi * i / n)) for i in range(n + 1)], "Paint", 24)
k.save(path("ball"), wobble=0.004, wobble_scale=9)

# ---- the plate that opens the gate: 1.1 m, in its frame ----
k = Kit("Coat", "Wood"); r = 0.55
k.box((-r + 0.07, 0, -r + 0.07), (r - 0.07, 0.035, r - 0.07), "Coat", 0.012)
for s in (-1, 1):
    z0, z1 = sorted((s * r, s * (r - 0.07)))
    k.box((-r, 0, z0), (r, 0.03, z1), "Wood", 0.01); k.box((z0, 0, -r), (z1, 0.03, r), "Wood", 0.01)
k.save(path("plate"), wobble=0.003, wobble_scale=5)
