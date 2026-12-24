import bpy, bmesh, sys
sys.path.insert(0, sys.argv[-2])
from mathutils import Vector
from blendkit import Builder, material, export
out = sys.argv[-1]
bpy.ops.wm.read_factory_settings(use_empty=True)
W, D, H, T = 9.0, 9.0, 4.2, 0.2
x0, x1, y0, y1 = -W/2, W/2, -D/2, D/2
wa, wb, wc, wd = -2.7, -0.9, 1.0, 3.0          # the window, in the back wall (Blender +y, the engine's -z)
mats = {"Floor": material("Floor", (0.42, 0.26, 0.15)), "Wall": material("Wall", (0.62, 0.55, 0.47)),
        "Ceiling": material("Ceiling", (0.35, 0.31, 0.28)), "Trim": material("Trim", (0.22, 0.13, 0.08)),
        "Frame": material("Frame", (0.38, 0.5, 0.42))}
B = Builder(mats); bm = B.bm
def quad(corners, slot, facing, cuts=0):
    vs = [bm.verts.new(c) for c in corners]; f = bm.faces.new(vs); f.normal_update()
    if f.normal.dot(Vector(facing)) < 0: f.normal_flip()
    f.material_index = B.slot(slot)
    if cuts: bmesh.ops.subdivide_edges(bm, edges=list(f.edges), cuts=cuts, use_grid_fill=True)
def rectY(xa, xb, za, zb, y, s, f, c=4): quad([(xa, y, za), (xb, y, za), (xb, y, zb), (xa, y, zb)], s, f, c)
def rectX(ya, yb, za, zb, x, s, f, c=4): quad([(x, ya, za), (x, yb, za), (x, yb, zb), (x, ya, zb)], s, f, c)
def rectZ(xa, xb, ya, yb, z, s, f, c=4): quad([(xa, ya, z), (xb, ya, z), (xb, yb, z), (xa, yb, z)], s, f, c)
# inside
rectZ(x0, x1, y0, y1, 0, "Floor", (0, 0, 1), 8); rectZ(x0, x1, y0, y1, H, "Ceiling", (0, 0, -1), 8)
rectY(x0, x1, 0, H, y0, "Wall", (0, 1, 0), 8); rectX(y0, y1, 0, H, x0, "Wall", (1, 0, 0), 8); rectX(y0, y1, 0, H, x1, "Wall", (-1, 0, 0), 8)
rectY(x0, x1, 0, wc, y1, "Wall", (0, -1, 0), 6); rectY(x0, x1, wd, H, y1, "Wall", (0, -1, 0), 6)
rectY(x0, wa, wc, wd, y1, "Wall", (0, -1, 0), 4); rectY(wb, x1, wc, wd, y1, "Wall", (0, -1, 0), 4)
# the outer shell the sun cannot cross
X0, X1, Y0, Y1, HT = x0-T, x1+T, y0-T, y1+T, H+T
rectZ(X0, X1, Y0, Y1, HT, "Ceiling", (0, 0, 1), 2)
rectY(X0, X1, 0, HT, Y0, "Wall", (0, -1, 0), 2); rectX(Y0, Y1, 0, HT, X0, "Wall", (-1, 0, 0), 2); rectX(Y0, Y1, 0, HT, X1, "Wall", (1, 0, 0), 2)
rectY(X0, X1, 0, wc, Y1, "Wall", (0, 1, 0), 2); rectY(X0, X1, wd, HT, Y1, "Wall", (0, 1, 0), 2)
rectY(X0, wa, wc, wd, Y1, "Wall", (0, 1, 0), 2); rectY(wb, X1, wc, wd, Y1, "Wall", (0, 1, 0), 2)
# the recess
rectZ(wa, wb, y1, Y1, wc, "Wall", (0, 0, 1)); rectZ(wa, wb, y1, Y1, wd, "Wall", (0, 0, -1))
rectX(y1, Y1, wc, wd, wa, "Wall", (1, 0, 0)); rectX(y1, Y1, wc, wd, wb, "Wall", (-1, 0, 0))
# the window: a chunky painted frame, a casing around the opening, two by two panes, and a deep sill for pots
ym, fw, fd = y1 + T*0.55, 0.045, 0.05
for x in (wa + fw, (wa + wb)/2, wb - fw): B.box((x - fw, ym - fd, wc), (x + fw, ym + fd, wd), "Frame", 0.02)
for z in (wc + fw, (wc + wd)/2, wd - fw): B.box((wa, ym - fd, z - fw), (wb, ym + fd, z + fw), "Frame", 0.02)
c = 0.09   # the casing, proud of the wall
B.box((wa - c, y1 - 0.035, wd), (wb + c, y1 + 0.01, wd + c), "Frame", 0.02)
B.box((wa - c, y1 - 0.035, wc), (wa, y1 + 0.01, wd), "Frame", 0.02)
B.box((wb, y1 - 0.035, wc), (wb + c, y1 + 0.01, wd), "Frame", 0.02)
B.box((wa - 0.16, y1 - 0.2, wc - 0.07), (wb + 0.16, y1 + 0.1, wc), "Frame", 0.025)    # the sill
B.box((wa - 0.05, y1 - 0.04, wc - 0.2), (wb + 0.05, y1, wc - 0.07), "Frame", 0.02)    # the apron under it
# skirting boards and beams, rounded
t, h = 0.05, 0.16
B.box((x0, y1 - t, 0), (x1, y1, h), "Trim", 0.015); B.box((x0, y0, 0), (x1, y0 + t, h), "Trim", 0.015)
B.box((x1 - t, y0 + t, 0), (x1, y1 - t, h), "Trim", 0.015); B.box((x0, y0 + t, 0), (x0 + t, y1 - t, h), "Trim", 0.015)
for yy in (-1.6, 1.6): B.box((x0, yy - 0.15, H - 0.34), (x1, yy + 0.15, H + 0.01), "Trim", 0.04, 3)
# planar texture coordinates, except for the wooden pieces, which keep their grain (blendkit.grain_uvs)
uv = bm.loops.layers.uv.verify()
wooden = {B.slot("Frame"), B.slot("Trim")}
for f in bm.faces:
    if f.material_index in wooden: continue
    n = f.normal
    for l in f.loops:
        q = l.vert.co
        l[uv].uv = (q.x, q.y) if abs(n.z) > .5 else ((q.y, q.z) if abs(n.x) > .5 else (q.x, q.z))
room = B.finish("Room", mats, wobble=0.018, wobble_scale=1.3, smooth=True, only_slots={"Frame", "Trim"})
export([room], out)
