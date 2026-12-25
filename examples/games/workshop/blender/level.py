# The workshop's level: the room, two platforms, a ramp, stairs and a gallery. Writes two models from the same numbers:
#   level.glb        what is drawn: planks, rounded edges, a window
#   level_solid.glb  what is touched: the same places as a few flat faces, smoother to walk on and cheaper to hit
# blender -b --python level.py -- <game/assets/models>
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import Kit, empty_scene

out = sys.argv[-1]
empty_scene()

# The room, inside: metres.
X0, X1, Z0, Z1, H, T = -8.0, 8.0, -5.0, 5.0, 5.2, 0.25
LOW, HIGH = 1.2, 2.4                       # the top of the platforms, and of the gallery
DECK = 0.09                                # how thick their planks are

drawn = Kit("Floor", "Wall", "Wood", "Coat", "Frame")
touched = Kit("Solid")

def solid_box(low, high): touched.box(low, high, "Solid", 0)
def both(low, high, slot, bevel=0.015):
    drawn.box(low, high, slot, bevel); solid_box(low, high)

# ---- the room ----
W0, W1, WY0, WY1 = -3.3, -0.5, 1.9, 3.7     # the window, in the back wall, behind the bridge
def back(x0, x1, y0, y1): drawn.quad([(x0, y0, Z0), (x1, y0, Z0), (x1, y1, Z0), (x0, y1, Z0)], "Wall", (0, 0, 1), 5)
drawn.quad([(X0, 0, Z0), (X1, 0, Z0), (X1, 0, Z1), (X0, 0, Z1)], "Floor", (0, 1, 0), 8)
back(X0, X1, 0, WY0); back(X0, X1, WY1, H); back(X0, W0, WY0, WY1); back(W1, X1, WY0, WY1)
drawn.quad([(X0, 0, Z0), (X0, 0, Z1), (X0, H, Z1), (X0, H, Z0)], "Wall", (1, 0, 0), 6)
drawn.quad([(X1, 0, Z0), (X1, 0, Z1), (X1, H, Z1), (X1, H, Z0)], "Wall", (-1, 0, 0), 6)
drawn.quad([(X0, H, Z0), (X1, H, Z0), (X1, H, Z1), (X0, H, Z1)], "Wall", (0, -1, 0), 6)
# The room is open toward the camera, as a stage: the thickness of its walls shows there, behind a wooden frame. An
# outer shell keeps the sun out.
drawn.box((X0 - T, H, Z0 - T), (X1 + T, H + T, Z1), "Wall", 0)
drawn.box((X0 - T, 0, Z0 - T), (X0 - 0.01, H, Z1), "Wall", 0)
drawn.box((X1 + 0.01, 0, Z0 - T), (X1 + T, H, Z1), "Wall", 0)
for x0, x1, y0, y1 in ((X0 - T, X1 + T, 0, WY0), (X0 - T, X1 + T, WY1, H), (X0 - T, W0, WY0, WY1), (W1, X1 + T, WY0, WY1)):
    drawn.box((x0, y0, Z0 - T), (x1, y1, Z0 - 0.01), "Wall", 0)
drawn.box((X0 - T - 0.05, -0.25, Z1), (X1 + T + 0.05, 0.0, Z1 + 0.18), "Wood", 0.03)
drawn.box((X0 - T - 0.05, H - 0.05, Z1), (X1 + T + 0.05, H + T + 0.05, Z1 + 0.18), "Wood", 0.03)
for x in (X0 - T / 2, X1 + T / 2): drawn.box((x - 0.18, 0, Z1), (x + 0.18, H, Z1 + 0.18), "Wood", 0.03)
# What stops a body: thick boxes behind the faces, and one in front, which is not drawn.
solid_box((X0 - 1, -1, Z0 - 1), (X1 + 1, 0, Z1 + 1))
solid_box((X0 - 1, H, Z0 - 1), (X1 + 1, H + 1, Z1 + 1))
solid_box((X0 - 1, 0, Z0 - 1), (X1 + 1, H, Z0))
solid_box((X0 - 1, 0, Z1 - 0.1), (X1 + 1, H, Z1 + 1))
solid_box((X0 - 1, 0, Z0), (X0, H, Z1)); solid_box((X1, 0, Z0), (X1 + 1, H, Z1))

# ---- the window: a painted frame, three by two panes, a sill ----
zf = Z0 - 0.1
for i in range(4):
    x = W0 + 0.05 + (W1 - W0 - 0.1) * i / 3
    drawn.box((x - 0.05, WY0, zf - 0.05), (x + 0.05, WY1, zf + 0.05), "Frame", 0.02)
for y in (WY0 + 0.05, (WY0 + WY1) / 2, WY1 - 0.05):
    drawn.box((W0, y - 0.05, zf - 0.05), (W1, y + 0.05, zf + 0.05), "Frame", 0.02)
for low, high in (((W0 - 0.12, WY1, Z0 - 0.02), (W1 + 0.12, WY1 + 0.12, Z0 + 0.05)),
                  ((W0 - 0.12, WY0, Z0 - 0.02), (W0, WY1, Z0 + 0.05)), ((W1, WY0, Z0 - 0.02), (W1 + 0.12, WY1, Z0 + 0.05)),
                  ((W0 - 0.18, WY0 - 0.08, Z0 - 0.1), (W1 + 0.18, WY0, Z0 + 0.22))):
    drawn.box(low, high, "Frame", 0.02)

# ---- skirting boards, and the beams the lamps hang from ----
drawn.box((X0, 0, Z0), (X1, 0.18, Z0 + 0.05), "Wood"); drawn.box((X0, 0, Z0), (X0 + 0.05, 0.18, Z1), "Wood")
drawn.box((X1 - 0.05, 0, Z0), (X1, 0.18, Z1), "Wood")
for x in (-5.0, -1.7, 3.2, 6.4): drawn.box((x - 0.14, H - 0.34, Z0), (x + 0.14, H, Z1), "Wood", 0.04)

# ---- a floor of planks laid front to back, on beams and posts ----
def deck(x0, x1, z0, z1, top, posts):
    count = round((x1 - x0) / 0.3); width = (x1 - x0) / count
    for i in range(count):
        end = 0.02 * ((i * 7) % 3)          # their ends are not quite in line
        drawn.box((x0 + i * width + 0.006, top - DECK, z0), (x0 + (i + 1) * width - 0.006, top, z1 - end), "Wood", 0.014)
    for z in (z0 + 0.12, z1 - 0.16):
        drawn.box((x0 + 0.03, top - DECK - 0.16, z - 0.06), (x1 - 0.03, top - DECK, z + 0.06), "Wood", 0.02)
    solid_box((x0, top - DECK - 0.1, z0), (x1, top, z1))
    for x, z in posts:
        both((x - 0.07, 0, z - 0.07), (x + 0.07, top - DECK, z + 0.07), "Wood", 0.02)

A0, A1, B0, B1, PZ = -7.95, -4.0, 0.4, 4.0, -2.2
deck(A0, A1, Z0 + 0.05, PZ, LOW, [(x, z) for x in (A0 + 0.15, A1 - 0.1) for z in (Z0 + 0.2, PZ - 0.16)])
deck(B0, B1, Z0 + 0.05, PZ, LOW, [(x, z) for x in (B0 + 0.1, B1 - 0.1) for z in (Z0 + 0.2, PZ - 0.16)])
# The posts the ropes of the bridge are tied to (scenes/workshop.scene, Bridge).
for x in (A1 - 0.1, B0 + 0.1):
    for z in (-4.2, -2.8): both((x - 0.06, LOW, z - 0.06), (x + 0.06, LOW + 1.0, z + 0.06), "Coat", 0.02)

# ---- the ramp, up to the first platform ----
R0, R1, foot = -7.4, -5.8, 1.4               # across, and where it meets the floor
slope = [(PZ, LOW), (foot, 0.0)]
length = ((foot - PZ) ** 2 + LOW ** 2) ** 0.5
up = (LOW / length, (foot - PZ) / length)    # (z, y) of its normal
for i in range(5):
    x = R0 + 0.16 + 0.32 * i; d = 0.07
    drawn.beam((x, LOW - up[1] * d / 2, PZ - up[0] * d / 2), (x, -up[1] * d / 2, foot - up[0] * d / 2), 0.31, d, "Wood", 0.012)
for i in range(6):                           # battens across, to hold the feet
    t = (i + 0.6) / 6; z = PZ + (foot - PZ) * t; y = LOW * (1 - t)
    drawn.beam((R0 + 0.05, y + 0.006, z), (R1 - 0.05, y + 0.006, z), 0.05, 0.02, "Coat", 0.006)
touched.solid([(R0, LOW, PZ), (R1, LOW, PZ), (R0, 0, foot), (R1, 0, foot), (R0, 0, PZ), (R1, 0, PZ)],
              [(0, 2, 3, 1), (0, 1, 5, 4), (2, 4, 5, 3), (0, 4, 2), (1, 3, 5)], "Solid")

# ---- the stairs, down from the second one: 0.2 up, 0.32 deep ----
S0, S1 = 2.3, 3.8
for i in range(5):
    top = LOW - 0.2 * (i + 1); z = PZ + 0.32 * i
    drawn.box((S0 + 0.03, 0, z), (S1 - 0.03, top - 0.05, z + 0.29), "Coat", 0.01)
    drawn.box((S0, top - 0.05, z - 0.01), (S1, top, z + 0.34), "Wood", 0.014)
    solid_box((S0, 0, z), (S1, top, z + 0.32))

# ---- the gallery the lift goes to, and the closet under it, behind the gate ----
C0, C1, CZ = 6.05, 7.95, -1.0
deck(C0, C1, Z0 + 0.05, CZ, HIGH, [(C1 - 0.1, Z0 + 0.2)])
wall_top = HIGH - DECK - 0.16
for i in range(13):                          # its left wall, of upright boards
    z = Z0 + 0.05 + 0.3 * i
    drawn.box((C0, 0, z + 0.004), (C0 + 0.06, wall_top, min(z + 0.296, CZ)), "Coat", 0.01)
solid_box((C0, 0, Z0), (C0 + 0.06, wall_top, CZ))
both((7.34, 0, CZ - 0.08), (C1, wall_top, CZ - 0.02), "Coat")      # beside the gate
both((C0, 0, CZ - 0.1), (C0 + 0.08, wall_top, CZ + 0.0), "Wood")    # the post its hinges are on
both((7.28, 0, CZ - 0.1), (7.36, wall_top, CZ + 0.0), "Wood")
# The rails of the lift.
for z in (-4.5, -2.6): drawn.box((5.98, 0, z - 0.05), (6.05, HIGH + 0.9, z + 0.05), "Frame", 0.015)

drawn.save(os.path.join(out, "level.glb"), wobble=0.016, wobble_scale=1.3, only={"Wood", "Frame"})
touched.save(os.path.join(out, "level_solid.glb"), smooth=False)
