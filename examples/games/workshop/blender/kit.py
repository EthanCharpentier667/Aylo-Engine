# What level.py and props.py share: the Atelier's modelling helpers (../../atelier/blender/blendkit.py), used with the
# game's own axes. Every position here is as in the game's files: metres, X right, Y up, Z toward the camera. Blender has
# Z up, so (x, y, z) of the game is (x, -z, y) there, and the exporter turns it back.
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "atelier", "blender"))
import bpy, bmesh
from mathutils import Vector
from blendkit import Builder, material, export

def flip(p): return (p[0], -p[2], p[1])

def empty_scene(): bpy.ops.wm.read_factory_settings(use_empty=True)

class Kit:
    """Builds one model out of pieces, each in the material slot it names."""
    def __init__(self, *slots):
        self.slots = slots
        self.materials = {s: bpy.data.materials.get(s) or material(s, (0.5, 0.4, 0.3)) for s in slots}
        self.builder = Builder(slots)
    def box(self, low, high, slot, bevel=0.012):
        a, b = flip(low), flip(high)            # turned, Z has its low and high ends the other way round
        self.builder.box([min(p) for p in zip(a, b)], [max(p) for p in zip(a, b)], slot, bevel)
    def beam(self, start, end, width, depth, slot, bevel=0.01):
        self.builder.beam(flip(start), flip(end), width, depth, slot, bevel)
    def lathe(self, profile, slot, segments=20, at=(0, 0, 0)):
        """A shape turned around the vertical axis through `at`: (radius, height) from bottom to top."""
        x, y, z = at
        first = len(self.builder.bm.verts)
        self.builder.lathe(profile, slot, segments)
        self.builder.bm.verts.ensure_lookup_table()
        for v in self.builder.bm.verts[first:]: v.co += Vector(flip((x, y, z)))
    def quad(self, corners, slot, facing, cuts=4):
        """A flat face that looks toward `facing`, cut into a grid. Its material paints it by its place in the world."""
        bm = self.builder.bm
        face = bm.faces.new([bm.verts.new(flip(c)) for c in corners]); face.normal_update()
        if face.normal.dot(Vector(flip(facing))) < 0: face.normal_flip()
        face.material_index = self.slots.index(slot)
        bm.loops.layers.uv.get("UVMap") or bm.loops.layers.uv.new("UVMap")     # the name blendkit's pieces use
        if cuts: bmesh.ops.subdivide_edges(bm, edges=list(face.edges), cuts=cuts, use_grid_fill=True)
    def solid(self, corners, faces, slot):
        """A closed shape from its corners and its faces, their normals turned out."""
        bm = self.builder.bm
        verts = [bm.verts.new(flip(c)) for c in corners]
        made = [bm.faces.new([verts[i] for i in f]) for f in faces]
        for f in made: f.material_index = self.slots.index(slot)
        bmesh.ops.recalc_face_normals(bm, faces=made)
    def save(self, path, wobble=0.0, wobble_scale=2.0, only=None, smooth=True):
        name = os.path.splitext(os.path.basename(path))[0]
        made = self.builder.finish(name, self.materials, wobble, wobble_scale, smooth, only)
        export([made], path)
        bpy.data.objects.remove(made)
