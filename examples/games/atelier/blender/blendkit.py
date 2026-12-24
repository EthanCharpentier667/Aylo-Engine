# Helpers to model the atelier's props in a hand-made, stylised way: rounded boxes, lathed shapes, a wobble.
import bpy, bmesh, math, random
from mathutils import Vector, Matrix, noise

_grain_random = random.Random(7)  # its own, so the scripts' random draws do not change

def grain_uvs(p, length_axis, sizes):
    """UVs for painted wood: u in metres along the length (shifted at random per piece, so pieces differ), v from 0 to
    1 across each face (0.5 its middle). Uses the piece's coordinates before it is placed, the cube's -0.5 to 0.5."""
    uv = p.loops.layers.uv.get("UVMap") or p.loops.layers.uv.new("UVMap")
    shift = _grain_random.uniform(0, 20)
    others = [a for a in range(3) if a != length_axis]
    for f in p.faces:
        n = f.normal
        across = others[0] if abs(n[others[0]]) < abs(n[others[1]]) else others[1]
        for l in f.loops:
            c = l.vert.co
            l[uv].uv = ((c[length_axis] + 0.5) * sizes[length_axis] + shift, min(max(c[across] + 0.5, 0.0), 1.0))

def material(name, color, image=None):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*color, 1)
    b.inputs['Roughness'].default_value = 1.0
    if image:
        t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(image)
        m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
    return m

class Builder:
    """Collects pieces into one bmesh; each piece names its material slot."""
    def __init__(self, slots):
        self.bm = bmesh.new(); self.slots = list(slots)
    def slot(self, name): return self.slots.index(name)
    def append(self, piece, slot):
        me = bpy.data.meshes.new("tmp")
        for f in piece.faces: f.material_index = self.slot(slot)
        piece.to_mesh(me); piece.free()
        self.bm.from_mesh(me); bpy.data.meshes.remove(me)
    def box(self, a, b, slot, bevel=0.01, segments=2):
        """A box between corners a and b, its edges rounded."""
        p = bmesh.new(); r = bmesh.ops.create_cube(p, size=1.0)
        a, b = Vector(a), Vector(b)
        for v in p.verts:
            v.co = Vector((a.x if v.co.x < 0 else b.x, a.y if v.co.y < 0 else b.y, a.z if v.co.z < 0 else b.z))
        if bevel > 0:
            bevel = min(bevel, 0.45 * min(abs(b.x - a.x), abs(b.y - a.y), abs(b.z - a.z)))
            bmesh.ops.bevel(p, geom=p.edges[:] + p.verts[:], offset=bevel, segments=segments, affect='EDGES', profile=0.5)
        size = b - a; lo = Vector((min(a.x, b.x), min(a.y, b.y), min(a.z, b.z)))
        sizes = [abs(size.x), abs(size.y), abs(size.z)]
        p.normal_update()
        for v in p.verts: v.co = Vector(((v.co[i] - lo[i]) / max(sizes[i], 1e-6) - 0.5 for i in range(3)))
        grain_uvs(p, sizes.index(max(sizes)), sizes)
        for v in p.verts: v.co = Vector(((v.co[i] + 0.5) * sizes[i] + lo[i] for i in range(3)))
        self.append(p, slot)
    def beam(self, a, b, w, d, slot, bevel=0.008):
        """A rounded beam from a to b, w by d across."""
        a, b = Vector(a), Vector(b); axis = b - a; L = axis.length
        p = bmesh.new(); bmesh.ops.create_cube(p, size=1.0)
        if bevel > 0:
            bmesh.ops.bevel(p, geom=p.edges[:] + p.verts[:], offset=min(bevel / max(w, d, 1e-4), 0.45), segments=2, affect='EDGES', profile=0.5)
        p.normal_update()
        grain_uvs(p, 2, [w, d, L])
        z = axis.normalized(); x = Vector((1, 0, 0)) if abs(z.x) < 0.9 else Vector((0, 1, 0))
        y = z.cross(x).normalized(); x = y.cross(z)
        M = Matrix((x, y, z)).transposed()
        for v in p.verts:
            v.co = a + M @ Vector((v.co.x * w, v.co.y * d, (v.co.z + 0.5) * L))
        self.append(p, slot)
    def lathe(self, profile, slot, segments=24, cap_bottom=False):
        """A shape of revolution around Z: profile is a list of (radius, z), bottom to top."""
        p = bmesh.new(); rings = []
        for r, z in profile:
            rings.append([p.verts.new((r * math.cos(2 * math.pi * i / segments), r * math.sin(2 * math.pi * i / segments), z)) for i in range(segments)])
        for k in range(len(rings) - 1):
            for i in range(segments):
                j = (i + 1) % segments
                p.faces.new([rings[k][i], rings[k][j], rings[k + 1][j], rings[k + 1][i]])
        if cap_bottom:
            p.faces.new(rings[0][::-1])
        bmesh.ops.recalc_face_normals(p, faces=p.faces[:])
        self.append(p, slot)
        return rings
    def disc(self, radius, z, slot, segments=24, wobble=0.0, seed=0.0):
        p = bmesh.new(); c = p.verts.new((0, 0, z)); ring = []
        for i in range(segments):
            a = 2 * math.pi * i / segments
            k = 1 + wobble * noise.noise(Vector((math.cos(a) * 2 + seed, math.sin(a) * 2, seed)))
            ring.append(p.verts.new((radius * k * math.cos(a), radius * k * math.sin(a), z)))
        for i in range(segments): p.faces.new([c, ring[i], ring[(i + 1) % segments]])
        self.append(p, slot)
    def finish(self, name, materials, wobble=0.0, wobble_scale=2.0, smooth=True, only_slots=None):
        """Wobbles the vertices with a smooth noise of their position (shared corners move together), then makes the
        object."""
        bm = self.bm
        if wobble > 0:
            moved = set()
            for f in bm.faces:
                if only_slots is not None and self.slots[f.material_index] not in only_slots: continue
                for v in f.verts:
                    if v in moved: continue
                    moved.add(v)
                    q = v.co * wobble_scale
                    v.co += Vector((noise.noise(q + Vector((3.1, 0, 0))), noise.noise(q + Vector((0, 7.3, 0))), noise.noise(q + Vector((0, 0, 11.7))))) * wobble
        bm.normal_update()
        me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
        for n in self.slots: me.materials.append(materials[n])
        for p in me.polygons: p.use_smooth = smooth
        o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o)
        if smooth:
            try:
                o.data.set_sharp_from_angle(angle=math.radians(50))
            except Exception:
                pass
        return o

def export(objs, path, fmt='AUTO'):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs: o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_yup=True,
                              export_image_format=fmt, export_jpeg_quality=90)
    print("OK", path)
