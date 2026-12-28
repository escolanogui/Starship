"""Build every Starship-catch model from public dimensions and export GLBs.

    blender -b --factory-startup -P tools/blender/build_models.py -- [name ...]

Geometry is written in the env's frame (metres, Y up) and converted on export.
Vertex data the shaders read:
    COLOR_0.rgb  sqrt(linear base colour)  COLOR_0.a  material id / 8
    TEXCOORD_0.x ambient occlusion 0..1    TEXCOORD_0.y per-part random 0..1
Materials: 0 painted steel, 1 stainless hull, 2 heat tiles, 3 concrete,
           4 white paint, 5 engine bell, 6 lamp, 7 grid-fin steel
"""
import bpy, math, os, random, sys
from mathutils import Vector
from mathutils.bvhtree import BVHTree

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "resources", "starship")
PAINT, STEEL, TILE, CONC, WHITE, BELL, LAMP, FIN = range(8)
R = 4.5
TAU = 2 * math.pi

DARK = (0.055, 0.058, 0.064)
DARKER = (0.030, 0.032, 0.036)
GREY = (0.16, 0.165, 0.17)
PALE = (0.52, 0.515, 0.49)     # Pad 2 tower paint, from Flight 16 footage
SS = (0.60, 0.60, 0.61)


class Part:
    def __init__(self, name):
        self.name, self.v, self.f, self.c, self.s = name, [], [], [], []
        random.seed(name)

    def add(self, verts, faces, col, mat, smooth=False):
        o, r = len(self.v), random.random()
        self.v += [tuple(p) for p in verts]
        for f in faces:
            self.f.append(tuple(i + o for i in f))
            self.c.append((*col, mat, r))
            self.s.append(smooth)

    def box(self, c, half, col=DARK, mat=PAINT, ax=None):
        """Box at c, half extents, ax = optional 3 axis vectors."""
        c = Vector(c)
        X, Y, Z = ax or (Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
        p = lambda a, b, d: c + X * half[0] * a + Y * half[1] * b + Z * half[2] * d
        q = [p(a, b, d) for a in (-1, 1) for b in (-1, 1) for d in (-1, 1)]
        self.add(q, [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)], col, mat)

    def beam(self, a, b, w, h=None, col=DARK, mat=PAINT, up=(0, 1, 0)):
        a, b = Vector(a), Vector(b)
        d = b - a
        L = d.length
        d.normalize()
        u = Vector(up)
        if abs(u.dot(d)) > 0.95:
            u = Vector((1, 0, 0))
        s = d.cross(u).normalized()
        self.box((a + b) / 2, (L / 2, (h or w) / 2, w / 2), col, mat, (d, s.cross(d), s))

    def tube(self, a, b, r, n=10, col=DARK, mat=PAINT, r2=None, caps=True):
        a, b = Vector(a), Vector(b)
        d = (b - a).normalized()
        u = Vector((0, 1, 0)) if abs(d.y) < 0.95 else Vector((1, 0, 0))
        s = d.cross(u).normalized()
        t = s.cross(d)
        r2 = r if r2 is None else r2
        ring = lambda c, q: [c + (s * math.cos(TAU * i / n) + t * math.sin(TAU * i / n)) * q for i in range(n)]
        A, B = ring(a, r), ring(b, r2)
        self.add(A + B, [(i, i + n, (i + 1) % n + n, (i + 1) % n) for i in range(n)], col, mat, True)
        if caps:
            self.add(A, [tuple(range(n))], col, mat)
            self.add(B, [tuple(reversed(range(n)))], col, mat)

    def lathe(self, prof, n, col, mat, x=0.0, z=0.0, a0=0.0, a1=TAU, inside=False, y0=0.0, colf=None):
        """Surface of revolution about Y. prof = [(r, y)] from the bottom up."""
        full = abs(a1 - a0 - TAU) < 1e-6
        m = n if full else n + 1
        V = []
        for r, y in prof:
            for i in range(m):
                t = a0 + (a1 - a0) * i / n
                V.append((x + r * math.cos(t), y0 + y, z + r * math.sin(t)))
        for j in range(len(prof) - 1):
            for_faces = []
            for i in range(n):
                k = (i + 1) % m
                q = (j * m + i, (j + 1) * m + i, (j + 1) * m + k, j * m + k)
                for_faces.append(tuple(reversed(q)) if inside else q)
            if j == 0:
                self.add(V, for_faces, col, mat, True)
                base = len(self.v) - len(V)
                tag = self.c[-1][4]
            else:
                for f in for_faces:
                    self.f.append(tuple(i + base for i in f))
                    self.c.append((*col, mat, tag))
                    self.s.append(True)

    def disc(self, r, y, n, col, mat, up=True, r0=0.0, x=0.0, z=0.0):
        P = [(x + r * math.cos(TAU * i / n), y, z + r * math.sin(TAU * i / n)) for i in range(n)]
        if r0 <= 0:
            self.add(P, [tuple(reversed(range(n))) if up else tuple(range(n))], col, mat)
        else:
            Q = [(x + r0 * math.cos(TAU * i / n), y, z + r0 * math.sin(TAU * i / n)) for i in range(n)]
            F = [(i, i + n, (i + 1) % n + n, (i + 1) % n) for i in range(n)]
            self.add(P + Q, F if up else [tuple(reversed(f)) for f in F], col, mat)

    def poly(self, pts, thick, col, mat, ax, col2=None, mat2=None):
        """Extruded polygon: pts in the (ax0, ax1) plane, thickness along ax2 (back side can differ)."""
        o, X, Y, Z = (Vector(a) for a in ax)
        n = len(pts)
        A = [o + X * p[0] + Y * p[1] + Z * thick / 2 for p in pts]
        B = [o + X * p[0] + Y * p[1] - Z * thick / 2 for p in pts]
        area = sum(pts[i][0] * pts[(i + 1) % n][1] - pts[(i + 1) % n][0] * pts[i][1] for i in range(n))
        flip = (area > 0) != (X.cross(Y).dot(Z) > 0)
        fa, fb = tuple(range(n)), tuple(reversed(range(n)))
        self.add(A, [fb if flip else fa], col, mat)
        self.add(B, [fa if flip else fb], col2 or col, mat if mat2 is None else mat2)
        for i in range(n):
            j = (i + 1) % n
            q = (0, 1, 2, 3) if flip else (3, 2, 1, 0)
            self.add([A[i], A[j], B[j], B[i]], [q], col, mat)

    def export(self, ao_dist=10.0, rays=28, floor=None):
        # Give every hard edge its own vertices so normals and AO stay crisp
        V, F = [], []
        for f, s in zip(self.f, self.s):
            if s:
                F.append(f)
            else:
                F.append(tuple(range(-len(V) - 1, -len(V) - 1 - len(f), -1)))
                V += [self.v[i] for i in f]
        n0 = len(self.v)
        F = [tuple(n0 - i - 1 if i < 0 else i for i in f) for f in F]
        V = self.v + V
        used = sorted({i for f in F for i in f})
        rm = {o: k for k, o in enumerate(used)}
        V = [V[i] for i in used]
        F = [tuple(rm[i] for i in f) for f in F]
        me = bpy.data.meshes.new(self.name)
        me.from_pydata([(p[0], -p[2], p[1]) for p in V], [], F)
        me.polygons.foreach_set("use_smooth", self.s)
        me.update()
        nrm = [v.normal.copy() for v in me.vertices]
        bv = BVHTree.FromPolygons([v.co for v in me.vertices], F)
        dirs = []
        for i in range(rays):      # spherical Fibonacci
            z = 1 - (2 * i + 1) / rays
            r, a = math.sqrt(1 - z * z), i * 2.399963
            dirs.append(Vector((r * math.cos(a), r * math.sin(a), z)))
        ao = []
        for v, n in zip(me.vertices, nrm):
            hit = tot = 0.0
            o = v.co + n * 0.06
            for d in dirs:
                w = d.dot(n)
                if w <= 0.05:
                    continue
                tot += w
                h = bv.ray_cast(o, d, ao_dist)
                if h[0] is not None:
                    hit += w * (1 - h[3] / ao_dist)
                elif floor is not None and d.z < 0 and (o.z - floor) / -d.z < ao_dist:
                    hit += w * (1 - (o.z - floor) / -d.z / ao_dist)
            ao.append(max(0.18, 1 - hit / max(tot, 1e-4)))
        col = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
        uv = me.uv_layers.new(name="UV")
        for p, c in zip(me.polygons, self.c):
            for li in p.loop_indices:
                col.data[li].color = (c[0] ** .5, c[1] ** .5, c[2] ** .5, (c[3] + 0.5) / 8)
                uv.data[li].uv = (ao[me.loops[li].vertex_index], 1 - c[4])
        ob = bpy.data.objects.new(self.name, me)
        for o in list(bpy.context.scene.collection.objects):
            bpy.context.scene.collection.objects.unlink(o)
        bpy.context.scene.collection.objects.link(ob)
        os.makedirs(OUT, exist_ok=True)
        path = os.path.join(OUT, self.name + ".glb")
        kw = dict(filepath=path, export_format="GLB", export_yup=True, export_apply=False, export_animations=False,
                  export_skins=False, export_morph=False, export_materials="NONE", export_normals=True, export_texcoords=True)
        props = bpy.ops.export_scene.gltf.get_rna_type().properties.keys()
        if "export_vertex_color" in props:
            kw["export_vertex_color"] = "ACTIVE"
        if "export_all_vertex_colors" in props:
            kw["export_all_vertex_colors"] = False
        bpy.ops.export_scene.gltf(**kw)
        me.calc_loop_triangles()
        print(f"MODEL {self.name:14s} tris {len(me.loop_triangles):6d}  verts~{len(me.vertices):6d}  {os.path.getsize(path)//1024} KB")


# --------------------------------------------------------------- vehicles
def bell_profile(re, h, rt):
    return [(re - (re - rt) * (t ** 1.9), h * t) for t in (0, .12, .28, .45, .62, .8, 1.0)]


def engine():
    """Raptor-class engine: exit plane at y=0, throat at the gimbal point y=1.9."""
    p = Part("engine")
    prof = bell_profile(0.65, 1.75, 0.17)
    p.lathe(prof, 20, (0.23, 0.22, 0.21), BELL)
    p.lathe([(r - 0.03, y) for r, y in prof], 20, (0.12, 0.10, 0.09), BELL, inside=True)
    p.disc(0.65, 0.0, 20, (0.2, 0.19, 0.18), BELL, up=False, r0=0.62)
    p.tube((0, 1.7, 0), (0, 2.6, 0), 0.24, 10, GREY, PAINT)
    p.tube((0.38, 1.35, 0.0), (0.38, 2.7, 0.0), 0.15, 8, GREY, PAINT)
    p.tube((-0.36, 1.45, 0.1), (-0.36, 2.7, 0.1), 0.17, 8, GREY, PAINT)
    p.export(1.5)


def vac_engine():
    p = Part("engine_vac")
    prof = bell_profile(1.25, 3.4, 0.2)
    p.lathe(prof, 24, (0.27, 0.25, 0.23), BELL)
    p.lathe([(r - 0.03, y) for r, y in prof], 24, (0.12, 0.10, 0.09), BELL, inside=True)
    p.export(2.5)


def ladder(p, prof_r, ys, n, col, mat):
    p.lathe([(prof_r, y) for y in ys], n, col, mat)


def booster():
    p = Part("booster")
    n = 72
    ys = [1.2, 2.2, 3.5, 5, 7, 10, 14, 19, 25, 31, 37, 43, 49, 54, 58, 61, 64, 66.5, 68.2]
    ladder(p, R, ys, n, SS, STEEL)
    # Engine bay: skirt lip, inner wall, heat shield between the engines
    p.disc(R, 1.2, n, SS, STEEL, up=False, r0=R - 0.12)
    p.lathe([(R - 0.12, 1.2), (R - 0.12, 2.3)], n, DARK, PAINT, inside=True)
    p.disc(R - 0.12, 2.3, n, DARKER, PAINT, up=False)
    # 20 fixed outer engines are part of the hull mesh
    for i in range(20):
        a = TAU * (i + 0.5) / 20
        x, z = 3.72 * math.cos(a), 3.72 * math.sin(a)
        prof = bell_profile(0.56, 1.7, 0.17)
        p.lathe(prof, 12, (0.23, 0.22, 0.21), BELL, x, z, y0=0.35)
        p.lathe([(r - 0.03, y) for r, y in prof[:5]], 12, (0.12, 0.10, 0.09), BELL, x, z, inside=True, y0=0.35)
    # Aft chines and external pressure bottles, raceway, plumbing
    for a in (0.62, math.pi - 0.62, math.pi + 0.62, -0.62):
        ca, sa = math.cos(a), math.sin(a)
        ax = (Vector((ca, 0, sa)), Vector((0, 1, 0)), Vector((-sa, 0, ca)))
        c = Vector((ca, 0, sa))
        p.box(c * (R + 0.35) + Vector((0, 12.5, 0)), (0.42, 10.2, 0.75), (0.50, 0.50, 0.51), STEEL, ax)
        p.add([c * (R - .05) + ax[2] * .75 + Vector((0, 22.7, 0)), c * (R - .05) - ax[2] * .75 + Vector((0, 22.7, 0)),
               c * (R + .77) - ax[2] * .75 + Vector((0, 22.7, 0)), c * (R + .77) + ax[2] * .75 + Vector((0, 22.7, 0)),
               c * R + ax[2] * .45 + Vector((0, 26.5, 0)), c * R - ax[2] * .45 + Vector((0, 26.5, 0))],
              [(3, 2, 5, 4), (0, 3, 4), (2, 1, 5)], (0.50, 0.50, 0.51), STEEL)
    p.box((R + 0.12, 36, 0), (0.16, 27, 0.38), (0.45, 0.45, 0.46), STEEL)
    p.tube((R + 0.18, 9, 0.75), (R + 0.18, 62, 0.75), 0.13, 6, (0.4, 0.4, 0.41), STEEL)
    for y in range(12, 62, 7):
        p.box((R + 0.15, y, 0.3), (0.22, 0.12, 0.75), GREY, PAINT)
    # Base quick-disconnect housing
    p.box((-R - 0.2, 5.4, 0), (0.45, 2.0, 1.3), GREY, PAINT)
    # Grid fin roots and catch pins
    for a in (math.pi / 2, -math.pi / 2, math.pi):
        d = Vector((math.cos(a), 0, math.sin(a)))
        t = Vector((-d.z, 0, d.x))
        p.box(d * (R + 0.1) + Vector((0, 63, 0)), (0.5, 0.95, 1.25), GREY, PAINT, (d, Vector((0, 1, 0)), t))
    for s in (1, -1):
        p.tube((0, 61.5 + 0.28, s * (R - 0.2)), (0, 61.5 + 0.28, s * (R + 1.35)), 0.28, 12, GREY, FIN)
        p.box((0, 62.2, s * (R + 0.35)), (0.75, 0.5, 0.45), GREY, FIN)
    # Integrated hot-stage ring: open truss over the forward dome
    p.disc(R, 68.2, n, SS, STEEL, up=True, r0=R - 0.45)
    p.lathe([(R - 0.45, 66.8), (R - 0.45, 68.2)], n, DARK, PAINT, inside=True)
    p.lathe([(4.05, 66.8), (3.6, 68.0), (2.7, 69.0), (1.5, 69.7), (0.02, 70.0)], 36, (0.34, 0.33, 0.33), STEEL)
    N = 24
    for i in range(N):
        a, b, c = TAU * i / N, TAU * (i + .5) / N, TAU * (i + 1) / N
        q = lambda t, y: (4.32 * math.cos(t), y, 4.32 * math.sin(t))
        p.beam(q(a, 68.1), q(b, 71.4), 0.24, 0.2, (0.36, 0.35, 0.34), STEEL)
        p.beam(q(b, 71.4), q(c, 68.1), 0.24, 0.2, (0.36, 0.35, 0.34), STEEL)
    p.lathe([(R, 71.3), (R, 72.3)], n, SS, STEEL)
    p.lathe([(R - 0.4, 71.3), (R - 0.4, 72.3)], n, DARK, STEEL, inside=True)
    p.disc(R, 72.3, n, SS, STEEL, up=True, r0=R - 0.4)
    p.disc(R, 71.3, n, SS, STEEL, up=False, r0=R - 0.4)
    p.export(6.0)


def grid_fin():
    """Hinge at the origin, fin extends along +X, flow along Y."""
    p = Part("grid_fin")
    L0, L1, W, T = 0.55, 6.0, 2.35, 0.62
    c = (0.13, 0.125, 0.12)
    out = [(L0, -W * .72), (L1 - .8, -W), (L1, -W + .7), (L1, W - .7), (L1 - .8, W), (L0, W * .72)]
    for i in range(6):
        a, b = out[i], out[(i + 1) % 6]
        p.beam((a[0], 0, a[1]), (b[0], 0, b[1]), 0.13, T * 2, c, FIN)

    def inside(x, z):
        if not L0 <= x <= L1:
            return False
        w = W * .72 + (W * .28) * min(1, (x - L0) / (L1 - .8 - L0))
        if x > L1 - .8:
            w = W - .7 * (x - L1 + .8) / .8
        return abs(z) <= w

    step = 0.86
    for s in (1, -1):
        for k in range(-8, 16):
            pts = [(x, s * (x - k * step)) for x in [L0 + (L1 - L0) * j / 220 for j in range(221)]]
            pts = [q for q in pts if inside(*q)]
            if len(pts) > 12:
                p.beam((pts[0][0], 0, pts[0][1]), (pts[-1][0], 0, pts[-1][1]), 0.06, T * 1.8, c, FIN)
    p.tube((-0.4, 0, 0), (L0 + .1, 0, 0), 0.42, 12, GREY, FIN)
    p.beam((L0, 0, 0), (L1 - .2, 0, 0), 0.24, T * 1.7, c, FIN)
    p.export(2.0)


NOSE0, SHIP_L = 37.8, 52.1


def ship_r(y):
    if y <= NOSE0:
        return R
    t = min(1.0, (y - NOSE0) / (SHIP_L - NOSE0))
    return max(R * (1 - t ** 2.15) ** 0.80, 0.0)


def ship():
    p = Part("ship")
    ys = [0.6, 1.4, 3, 6, 9.5, 13, 17, 21, 25, 29, 33, 36, 37.8]
    ny = [NOSE0 + (SHIP_L - NOSE0) * (1 - (1 - t / 22) ** 1.5) for t in range(1, 23)]
    prof = [(ship_r(y), y) for y in ys + ny]
    prof[-1] = (0.03, SHIP_L)
    # Tiles: belly (-X) side, wrapping slightly past the sides; steel elsewhere
    h = math.radians(97)
    p.lathe(prof, 44, (0.020, 0.020, 0.023), TILE, a0=math.pi - h, a1=math.pi + h)
    p.lathe(prof, 38, SS, STEEL, a0=-math.pi + h, a1=math.pi - h)
    # Engine bay
    p.disc(R, 0.6, 72, DARK, STEEL, up=False, r0=R - 0.1)
    p.lathe([(R - 0.1, 0.6), (R - 0.1, 3.8)], 48, DARK, PAINT, inside=True)
    p.disc(R - 0.1, 3.8, 48, DARKER, PAINT, up=False)
    # Flap roots, catch fittings, docking/propellant-transfer ports, raceway
    for s in (1, -1):
        t = math.radians(97) * s
        p.box((R * math.cos(t), 7.4, R * math.sin(t)), (0.75, 6.6, 0.42), (0.02, 0.02, 0.023), TILE,
              (Vector((math.cos(t - 1.5708), 0, math.sin(t - 1.5708))), Vector((0, 1, 0)), Vector((math.cos(t), 0, math.sin(t)))))
        p.tube((0, 37.5 + .26, s * (R - .2)), (0, 37.5 + .26, s * (R + 1.35)), 0.26, 12, GREY, FIN)
        p.box((0, 38.1, s * (R + .22)), (0.6, 0.45, 0.4), GREY, FIN)
        for y in (17.5, 27.0):
            a = 0.55 * s
            p.tube((R * .98 * math.cos(a), y, R * .98 * math.sin(a)), ((R + .28) * math.cos(a), y, (R + .28) * math.sin(a)),
                   0.5, 16, GREY, FIN)
    p.box((R + 0.08, 17, 0), (0.12, 14.5, 0.3), (0.45, 0.45, 0.46), STEEL)
    # Payload slot outline
    for y in (32.4, 33.9):
        p.beam((R * math.cos(.95) + .03, y, -R * math.sin(.95)), (R + .05, y, -.0), 0.05, 0.05, DARK, PAINT)
    p.export(5.0)


def flaps():
    """Flap hinge along Y at the origin, plate extends along +Z, belly side toward -X."""
    for name, pts in (("flap_fwd", [(-3.6, 0), (-3.1, 2.4), (0.6, 3.05), (2.4, 2.35), (3.9, 0.35), (4.0, 0)]),
                      ("flap_aft", [(-5.9, 0), (-5.9, 3.6), (-4.6, 4.45), (0.2, 4.45), (6.3, 0.9), (6.6, 0)])):
        p = Part(name)
        p.poly(pts, 0.34, (0.020, 0.020, 0.023), TILE, ((0, 0, 0), (0, 1, 0), (0, 0, 1), (-1, 0, 0)), SS, STEEL)
        lo, hi = pts[0][0], pts[-1][0]
        p.tube((0, lo + .1, 0), (0, hi - .1, 0), 0.40, 12, (0.02, 0.02, 0.023), TILE)
        p.export(2.0)


# --------------------------------------------------------------- tower
def tower():
    p = Part("tower")
    H, h = 146.0, 6.0
    lv = [15.0 + (H - 15.0) * i / 22 for i in range(23)]
    corners = [(h, h), (-h, h), (-h, -h), (h, -h)]
    for x, z in corners:
        p.beam((x, 0, z), (x, H, z), 1.15, 1.15, PALE)
    # Clad base
    p.box((0, 7.5, 0), (h - .15, 7.5, h - .15), (0.12, 0.125, 0.13), PAINT)
    for s in (1, -1):
        for y in (4, 8, 12):
            p.box((0, y, s * h), (h - .5, .12, .12), DARKER)
            p.box((s * h, y, 0), (.12, .12, h - .5), DARKER)
    for i, y in enumerate(lv):
        for k in range(4):
            a, b = corners[k], corners[(k + 1) % 4]
            p.beam((a[0], y, a[1]), (b[0], y, b[1]), 0.55, 0.6, PALE)
            if i < len(lv) - 1:
                y2 = lv[i + 1]
                m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
                p.beam((a[0], y, a[1]), (m[0], y2, m[1]), 0.42, None, PALE)     # K bracing
                p.beam((b[0], y, b[1]), (m[0], y2, m[1]), 0.42, None, PALE)
        if i < len(lv) - 1:
            p.beam((-h, y, -h), (h, y, h), 0.3)
            # Landings and stair flights inside
            p.box((-2.6, y + .3, 0), (1.9, .07, 4.8), GREY)
            y2 = lv[i + 1]
            s = 1 if i % 2 else -1
            p.beam((-3.2, y + .3, -4 * s), (-3.2, y2 + .3, 4 * s), 1.1, 0.16, GREY)
    # Lift shaft and risers
    for x, z in ((.6, -1.6), (.6, 1.6), (3.6, -1.6), (3.6, 1.6)):
        p.beam((x, 0, z), (x, H, z), 0.26)
    for z, r in ((-4.4, .34), (-3.5, .26), (-2.8, .2), (4.2, .3), (3.4, .2)):
        p.tube((-h - .55, 2, z), (-h - .55, 104, z), r, 8, (0.30, 0.30, 0.31))
    # Carriage rails on the catch face and the two sides
    for s in (1, -1):
        p.beam((h + .75, 14, s * 4.9), (h + .75, 142, s * 4.9), 0.5, 0.55, GREY)
        p.beam((s and -1.0, 14, s * (h + .75)), (-1.0, 142, s * (h + .75)), 0.45, 0.5, GREY)
        for y in lv[:-1]:
            p.box((h + .45, y, s * 4.9), (.4, .3, .35), DARK)
    # Drawworks cables
    for s in (1, -1):
        for o in (0, .35, .7):
            p.beam((h + .5, 20, s * (1.2 + o)), (h + .5, H + 2, s * (1.2 + o)), 0.07, 0.07, DARKER)
    # Crown: deck, parapet, sheave frames, lightning mast
    p.box((0, H + .3, 0), (h + 1.0, .3, h + 1.0), GREY)
    for k in range(4):
        a, b = corners[k], corners[(k + 1) % 4]
        q = 1.13
        for y in (H + 1.2, H + 2.0):
            p.beam((a[0] * q, y, a[1] * q), (b[0] * q, y, b[1] * q), 0.09, 0.09, GREY)
        for t in range(9):
            t /= 8
            x, z = (a[0] + (b[0] - a[0]) * t) * q, (a[1] + (b[1] - a[1]) * t) * q
            p.beam((x, H + .5, z), (x, H + 2.0, z), 0.08, 0.08, GREY)
    # Machinery house: corrugated box over the top section, overhanging the catch side
    p.box((1.0, H - 4.0, 0), (h + 1.5, 3.7, h + .35), PALE)
    for i in range(14):
        x = -h - .1 + i * 1.08
        for s in (1, -1):
            p.box((x, H - 4.0, s * (h + .42)), (.13, 3.5, .10), (0.44, 0.435, 0.415))
    for i in range(11):
        p.box((h + 2.57, H - 4.0, -h + i * 1.2), (.10, 3.5, .13), (0.44, 0.435, 0.415))
    p.beam((h + 1.6, H - 11.5, -4.9), (h + 2.2, H - 7.8, -4.9), .4, None, PALE)
    p.beam((h + 1.6, H - 11.5, 4.9), (h + 2.2, H - 7.8, 4.9), .4, None, PALE)
    p.tube((-3.5, H + .5, 3.5), (-3.5, H + 7, 3.5), .22, 8, GREY)
    p.tube((-3.5, H + 7, 3.5), (-3.5, H + 14, 3.5), .09, 6, GREY)
    # Work lights
    for y in (40, 72, 104, 136):
        for x, z in corners:
            p.box((x * 1.12, y, z * 1.12), (.22, .16, .22), (1, .93, .8), LAMP)
    # Ship quick-disconnect arm, parked swung back
    y0, a = 88.0, math.radians(118)
    d = Vector((math.cos(a), 0, math.sin(a)))
    s = Vector((-d.z, 0, d.x))
    o = Vector((h - 1, y0, h + .8))
    p.box(o + Vector((0, 2, 0)), (1.0, 3.6, 1.0), GREY)
    L = 17.0
    P = lambda t, u, w: tuple(o + d * t + Vector((0, u, 0)) + s * w)
    for w in (-1.3, 1.3):
        for u in (0, 4):
            p.beam(P(0, u, w), P(L, u * .8 + .5, w), .34)
        for i in range(6):
            t0, t1 = L * i / 6, L * (i + 1) / 6
            p.beam(P(t0, 0, w), P(t1, 3.6, w) if i % 2 else P(t1, .5, w), .22)
            p.beam(P(t0, 4 if i % 2 else .3, w), P(t1, .4 if i % 2 else 3.7, w), .22)
    p.box(P(L, 1.8, 0), (1.2, 2.0, 1.6), GREY, PAINT, (d, Vector((0, 1, 0)), s))
    p.tube(P(0, 4.3, .5), P(L, 3.8, .5), .24, 8, (0.35, 0.35, 0.36))
    p.tube(P(0, 4.3, -.4), P(L, 3.8, -.4), .24, 8, (0.35, 0.35, 0.36))
    p.export(9.0, 24, floor=0.0)


def carriage():
    """Arm carriage. Origin on the tower axis at rail height."""
    p = Part("carriage")
    X = 7.5
    for s in (1, -1):
        p.tube((X, -9.2, s * 6.9), (X, 1.0, s * 6.9), .62, 14, GREY)          # hinge posts
        for y in (-8.6, -4.2, .4):
            p.box((X, y, s * 6.9), (1.0, .42, .95), DARK)
        p.beam((X, -8.6, s * 6.9), (X, -8.6, 0), .8, .9)
        for y0, y1 in ((-8.6, -4.2), (-4.2, .4)):
            p.beam((X, y0, s * 6.2), (X, y1, 0), .5)
            p.beam((X, y1, s * 6.2), (X, y0, 0), .5)
        # Side frames wrapping the tower
        for y in (-8.6, -4.2, .4):
            p.beam((X, y, s * 7.6), (-3.2, y, s * 7.6), .6, .7)
        p.beam((X, -8.6, s * 7.6), (2.0, .4, s * 7.6), .42)
        p.beam((2.0, .4, s * 7.6), (-3.2, -8.6, s * 7.6), .42)
        p.beam((2.0, -8.6, s * 7.6), (2.0, .4, s * 7.6), .42)
        p.beam((-3.2, -8.6, s * 7.6), (-3.2, .4, s * 7.6), .6)
        p.box((-1.0, -8.0, s * 7.0), (.8, .5, .5), GREY)
        p.box((-1.0, -.2, s * 7.0), (.8, .5, .5), GREY)
        p.tube((X - 1.2, -6.0, s * 5.2), (X - .2, -6.0, s * 2.0), .3, 10, (0.45, 0.45, 0.46))   # arm actuators
    for y in (-4.2, .4):
        p.beam((X, y, -6.9), (X, y, 6.9), .8, .9)
    p.beam((X, -8.6, 0), (X, .4, 0), .7)
    p.box((X + .3, 1.6, 0), (.8, .9, 1.6), GREY)
    for y in (-13.5, 4.5):       # round walkways above and below the hinges
        q = [(9.6 * math.cos(TAU * i / 12 + .262), 9.6 * math.sin(TAU * i / 12 + .262)) for i in range(13)]
        for a, b in zip(q, q[1:]):
            if a[0] > 8.0 and y > 0: continue
            p.beam((a[0], y, a[1]), (b[0], y, b[1]), 1.3, .16)
            for d in (.6, 1.15): p.beam((a[0] * 1.06, y + d, a[1] * 1.06), (b[0] * 1.06, y + d, b[1] * 1.06), .09)
            p.beam((a[0], y, a[1]), (a[0] * .82, y - 1.7, a[1] * .82), .22)
            p.beam((a[0] * 1.06, y, a[1] * 1.06), (a[0] * 1.06, y + 1.15, a[1] * 1.06), .09)
    p.export(6.0)


def arm(side):
    """Catch arm: hinge at the origin, rail along +X with its top at y=0.
    side=+1: the +Z arm, whose inner face looks toward -Z."""
    p = Part("arm_l" if side > 0 else "arm_r")
    L, n = 25.5, 9
    zi, zo = -.75, 2.3
    dep = lambda x: 8.2 - (8.2 - 2.9) * min(1, max(0, (x - 1.5) / (L - 1.5))) ** .8
    P = lambda x, y, z: (x, y, z * side)
    top = -.75
    xs = [1.0 + (L - 1.0) * i / n for i in range(n + 1)]
    for z in (zi, zo):
        p.beam(P(-.3, top, z), P(L, top, z), .62, .7)
        for i in range(n):
            a, b = xs[i], xs[i + 1]
            p.beam(P(a, -dep(a), z), P(b, -dep(b), z), .5, .55)
            m = (a + b) / 2
            p.beam(P(a, -dep(a), z), P(m, top, z), .34)
            p.beam(P(m, top, z), P(b, -dep(b), z), .34)
        for x in xs:
            p.beam(P(x, -dep(x), z), P(x, top, z), .3)
    for i, x in enumerate(xs):
        p.beam(P(x, -dep(x), zi), P(x, -dep(x), zo), .32)
        p.beam(P(x, top, zi), P(x, top, zo), .32)
        if i < n:
            p.beam(P(x, top, zi), P(xs[i + 1], top, zo), .24)
            p.beam(P(x, -dep(x), zo), P(xs[i + 1], -dep(xs[i + 1]), zi), .24)
    # Landing rail with its shock-absorber stools
    p.box(P(14.2, -.14, 0), (10.6, .14, .95), (0.20, 0.20, 0.205), FIN)
    for x in range(5, 25, 2):
        p.box(P(x, -.36, 0), (.26, .16, .6), GREY)
    # Inner-face bumpers that roll along the hull
    for y in (-1.7, -2.9):
        p.beam(P(7, y, -.98), P(24.5, y, -.98), .16, .5, (0.10, 0.10, 0.105))
    # Walkway and handrail along the outer top edge
    p.box(P(12.5, -.32, 1.75), (12.0, .05, .55), GREY)
    p.tube(P(12.0, .30, 1.7), P(24.0, .30, 1.7), .42, 10, PALE)
    for y in (.35, .85):
        p.beam(P(.8, y, 2.3), P(24.5, y, 2.3), .06, .06, GREY)
    for i in range(13):
        p.beam(P(.8 + i * 1.97, -.3, 2.3), P(.8 + i * 1.97, .85, 2.3), .06, .06, GREY)
    # Tip hook and lamps
    for z in (zi, zo):
        p.beam(P(L, top, z), P(L, -dep(L), z), .5, .5)
    p.beam(P(L, -dep(L), zi), P(L, -dep(L), zo), .45)
    p.beam(P(L, top, zi), P(L, -dep(L), zo), .28)
    p.box(P(L + .1, -.62, .8), (.3, .5, 1.75), DARK)
    for x in (9, 17, 25):
        p.box(P(x, -.05, 2.5), (.2, .14, .14), (1, .93, .8), LAMP)
    # Hinge knuckles
    for y in (-8.0, -4.2, -.7):
        p.tube((0, y - .5, 0), (0, y + .5, 0), 1.0, 14, GREY)
        p.beam(P(0, y, 0), P(1.6, max(y, -dep(1.6)), zi), .55)
        p.beam(P(0, y, 0), P(1.6, max(y, -dep(1.6)), zo), .55)
    p.export(5.0)


# --------------------------------------------------------------- site
def mount():
    """Launch mount, flame trench and deluge plumbing. Origin at ground under the vehicle axis."""
    p = Part("mount")
    CO, SO = (0.36, 0.35, 0.33), (0.13, 0.13, 0.135)
    T = 19.0
    # Table with a round opening
    n, ri, w = 40, 5.6, 11.5
    inner = [(ri * math.cos(TAU * i / n), ri * math.sin(TAU * i / n)) for i in range(n)]

    def sq(a):
        c, s = math.cos(a), math.sin(a)
        k = min(w / max(abs(c), 1e-6), w / max(abs(s), 1e-6), w * 1.28)
        return (k * c, k * s)
    outer = [sq(TAU * i / n) for i in range(n)]
    for i in range(n):
        j = (i + 1) % n
        a, b, c, d = inner[i], inner[j], outer[j], outer[i]
        p.add([(a[0], T, a[1]), (b[0], T, b[1]), (c[0], T, c[1]), (d[0], T, d[1])], [(0, 1, 2, 3)], SO, PAINT)
        p.add([(a[0], T - 5, a[1]), (b[0], T - 5, b[1]), (c[0], T - 5, c[1]), (d[0], T - 5, d[1])], [(3, 2, 1, 0)], SO, PAINT)
        p.add([(d[0], T, d[1]), (c[0], T, c[1]), (c[0], T - 5, c[1]), (d[0], T - 5, d[1])], [(0, 1, 2, 3)], SO, PAINT)
        p.add([(a[0], T, a[1]), (b[0], T, b[1]), (b[0], T - 5, b[1]), (a[0], T - 5, a[1])], [(3, 2, 1, 0)], SO, PAINT)
        if i % 2 == 0:
            x, z = 4.95 * math.cos(TAU * i / n), 4.95 * math.sin(TAU * i / n)
            p.box((x, T + .35, z), (.32, .6, .32), GREY, FIN)
    # Legs either side of the trench
    for sx in (1, -1):
        for sz in (1, -1):
            p.box((sx * 9.6, 7, sz * 8.4), (1.7, 7.0, 2.0), CO, CONC)
            p.beam((sx * 9.6, 3, sz * 6.4), (sx * 9.6, 13, 0), .8, .8, SO)
        p.box((sx * 9.6, 1.6, 0), (2.2, 1.6, 27), CO, CONC)         # trench walls
        p.box((sx * 9.6, 3.4, 0), (2.4, .2, 27.2), SO)
        for z in range(-24, 25, 4):
            p.beam((sx * 11.9, 3.5, z), (sx * 11.9, 4.7, z), .07, .07, GREY)
        for y in (4.1, 4.7):
            p.beam((sx * 11.9, y, -24), (sx * 11.9, y, 24), .06, .06, GREY)
        # Deluge manifolds
        p.tube((sx * 13.8, 1.3, -30), (sx * 13.8, 1.3, 34), .75, 14, (0.52, 0.52, 0.53), WHITE)
        for z in (-14, -5, 5, 14):
            p.tube((sx * 13.8, 1.3, z), (sx * 7.5, 1.0, z), .42, 10, (0.52, 0.52, 0.53), WHITE)
    # Two-way flame deflector: water-cooled steel wedge
    V = []
    prof = [(0, 9.0), (3.0, 7.6), (6.5, 4.9), (11, 2.2), (17, .7), (26, .12)]
    for s in (1, -1):
        for (z0, y0), (z1, y1) in zip(prof, prof[1:]):
            q = [(-7.4, y0, s * z0), (7.4, y0, s * z0), (7.4, y1, s * z1), (-7.4, y1, s * z1)]
            p.add(q, [(0, 3, 2, 1) if s > 0 else (0, 1, 2, 3)][:1] if s < 0 else [(3, 2, 1, 0)], (0.22, 0.20, 0.18), FIN)
    # Service stair and boxes
    p.box((-15.8, 5, 6), (1.6, 5, 2.4), SO)
    for i in range(6):
        p.box((-13.6, 1.5 + i * 3, -10), (1.6, .1, 1.6), GREY)
    for a in (-1.5, 1.5):
        for b in (-1.5, 1.5):
            p.beam((-13.6 + a, 0, -10 + b), (-13.6 + a, 19.5, -10 + b), .2)
    p.export(9.0, 28, floor=0.0)


def tank_v(p, x, z, r, h, col=(0.62, 0.61, 0.58)):
    p.lathe([(r, 0), (r, h * .25), (r, h * .5), (r, h * .75), (r, h), (r * .92, h + r * .22), (r * .6, h + r * .42), (.05, h + r * .5)],
            32, col, WHITE, x, z)
    p.tube((x + r + .3, 0, z), (x + r + .3, h, z), .16, 6, GREY)
    for i in range(12):
        a, b = TAU * i / 12, TAU * (i + 1) / 12
        q = r * .93
        p.beam((x + q * math.cos(a), h + 1.9, z + q * math.sin(a)), (x + q * math.cos(b), h + 1.9, z + q * math.sin(b)), .09, .09, GREY)
        p.beam((x + q * math.cos(a), h, z + q * math.sin(a)), (x + q * math.cos(a), h + 1.9, z + q * math.sin(a)), .08, .08, GREY)


def tank_h(p, x, z, r, L, along_x=True, col=(0.66, 0.66, 0.64)):
    y = r + 1.7
    d = (1, 0) if along_x else (0, 1)
    e = lambda t: (x + d[0] * t, y, z + d[1] * t)
    p.tube(e(-L / 2), e(L / 2), r, 24, col, WHITE, caps=False)
    for s in (1, -1):
        p.tube(e(s * L / 2), e(s * (L / 2 + r * .3)), r, 24, col, WHITE, r2=r * .8, caps=False) if s > 0 else \
            p.tube(e(-(L / 2 + r * .3)), e(-L / 2), r * .8, 24, col, WHITE, r2=r, caps=False)
        p.tube(e(s * (L / 2 + r * .3)), e(s * (L / 2 + r * .45)), r * .8, 24, col, WHITE, r2=.1) if s > 0 else \
            p.tube(e(-(L / 2 + r * .45)), e(-(L / 2 + r * .3)), .1, 24, col, WHITE, r2=r * .8)
    for t in (-.33, 0, .33):
        q = e(t * L)
        p.box((q[0], y / 2, q[2]), (.5, y / 2, r * .8) if along_x else (r * .8, y / 2, .5), (0.35, 0.34, 0.32), CONC)


def site():
    """Tank farm, pipe racks, buildings, light masts, fences. World coordinates."""
    p = Part("site")
    for i in range(9):          # horizontal sub-cooled propellant tanks
        tank_h(p, -92, -44 + i * 11.5, 2.4, 38)
    for i in range(3):
        tank_h(p, -140, -36 + i * 14, 2.8, 34)
    for x, z, r, h in ((-88, 84, 5.4, 25), (-104, 84, 5.4, 25), (-120, 84, 5.4, 25), (-96, 100, 5.4, 28), (-114, 100, 5.4, 28),
                       (-48, 66, 2.6, 17), (-41, 66, 2.6, 17), (-34, 66, 2.6, 17)):   # water / gas storage
        tank_v(p, x, z, r, h)
    # Pipe rack to the tower
    for x in range(-66, -8, 8):
        for z in (-3, 3):
            p.beam((x, 0, z), (x, 6.4, z), .4)
        p.beam((x, 6.2, -3.4), (x, 6.2, 3.4), .45)
        p.beam((x, 4.2, -3.4), (x, 4.2, 3.4), .35)
    for z, y, r in ((-2.4, 6.9, .42), (-1.2, 6.9, .42), (.1, 6.8, .3), (1.1, 6.8, .3), (2.3, 6.95, .46), (-1.8, 4.8, .3), (0, 4.8, .3), (1.8, 4.8, .3)):
        p.tube((-70, y, z), (-7, y, z), r, 8, (0.50, 0.50, 0.51), WHITE)
    p.tube((-71, 2.4, -48), (-71, 2.4, 52), .5, 10, (0.50, 0.50, 0.51), WHITE)
    for z in range(-44, 50, 23):
        p.tube((-71, 2.4, z), (-71, 6.9, z * .05), .3, 6, (0.50, 0.50, 0.51), WHITE)
    # Bunkers, pump skids, containers
    random.seed(4)
    for x, z, a, h, b, c, m in ((-50, -30, 9, 3.2, 5, (0.40, 0.39, 0.36), CONC), (-48, 24, 6, 2.6, 8, (0.40, 0.39, 0.36), CONC),
                                (-150, 40, 12, 4, 7, (0.45, 0.45, 0.44), WHITE), (-30, -52, 7, 2.2, 3, (0.30, 0.30, 0.31), PAINT),
                                (-28, 40, 5, 2, 3, (0.28, 0.29, 0.30), PAINT), (-160, -30, 8, 3.4, 14, (0.45, 0.45, 0.44), WHITE)):
        p.box((x, h, z), (a, h, b), c, m)
        p.box((x + a * .3, h * 2 + .6, z), (1.4, .6, 1.1), GREY)
    for i in range(16):
        x, z = random.uniform(-170, -110), random.uniform(-90, -58)
        p.box((x, 1.3, z), (6.1, 1.3, 1.22) if i % 3 else (1.22, 1.3, 6.1),
              random.choice([(0.42, 0.42, 0.41), (0.10, 0.17, 0.26), (0.33, 0.12, 0.06), (0.22, 0.22, 0.22)]), PAINT)
    # Sea wall / trench berm on the Gulf side
    for z in range(-90, 91, 6):
        p.box((86, 1.1, z), (.35, 1.1, 2.9), (0.38, 0.37, 0.35), CONC)
    # Light masts and lightning masts
    for x, z, h in ((62, 58, 32), (62, -58, 32), (-22, 86, 32), (-22, -86, 32), (-128, 62, 26), (-128, -56, 26)):
        p.tube((x, 0, z), (x, h, z), .34, 8, GREY, r2=.18)
        p.box((x, h + .4, z), (1.7, .55, .3), GREY)
        for k in range(5):
            p.box((x - 1.3 + k * .65, h + .4, z + .34 * (-1 if z > 0 else 1)), (.24, .3, .06), (1, .93, .8), LAMP)
    # Perimeter fence
    for a, b in (((-185, -108), (92, -108)), ((92, -108), (92, 116)), ((92, 116), (-185, 116)), ((-185, 116), (-185, -108))):
        L = math.dist(a, b)
        k = int(L / 7)
        for i in range(k + 1):
            t = i / k
            x, z = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t
            p.beam((x, 0, z), (x, 2.6, z), .1, .1, GREY)
        for y in (.3, 2.5):
            p.beam((a[0], y, a[1]), (b[0], y, b[1]), .07, .07, GREY)
    # Vehicles parked by the road
    for i in range(14):
        x, z = -178 + random.uniform(0, 3), -50 + i * 5.2
        c = random.choice([(0.6, 0.6, 0.6), (0.03, 0.03, 0.035), (0.25, 0.04, 0.03), (0.3, 0.31, 0.33)])
        p.box((x, .85, z), (2.5, .45, .95), c, WHITE)
        p.box((x - .3, 1.55, z), (1.3, .33, .85), (0.02, 0.025, 0.03), WHITE)
    p.export(8.0, 20, floor=0.0)


def town():
    """Far production site, seen on the inland horizon. Local origin at its centre."""
    p = Part("town")
    W, G = (0.50, 0.50, 0.50), (0.20, 0.21, 0.22)
    for x, z, a, h, b in ((0, 0, 22, 45, 18), (52, 6, 22, 46, 20), (-62, 0, 20, 33, 16)):    # assembly bays
        p.box((x, h, z), (a, h, b), W, WHITE)
        for i in range(1, 9):
            p.box((x, h * 2 * i / 9, z), (a + .25, .5, b + .25), G, PAINT)
        p.box((x + a, h * .92, z), (.4, h * .88, b * .6), G, PAINT)
    p.box((20, 12, 95), (130, 12, 55), W, WHITE)
    p.box((20, 24.6, 95), (131, .7, 56), G, PAINT)
    p.box((150, 9, -20), (30, 9, 30), W, WHITE)
    random.seed(9)
    for i in range(40):
        x, z, h = random.uniform(-220, 260), random.uniform(-150, -60), random.uniform(2, 6)
        p.box((x, h, z), (random.uniform(5, 14), h, random.uniform(5, 12)), random.choice([W, G, (0.35, 0.33, 0.30)]), WHITE)
    for x, z, h in ((-20, 40, 95), (95, -10, 80)):     # cranes
        p.beam((x, 0, z), (x + 25, h, z), 1.2, 1.2, (0.35, 0.12, 0.04))
        p.beam((x, 6, z), (x - 14, 30, z), .8, .8, (0.35, 0.12, 0.04))
        p.beam((x - 14, 30, z), (x + 25, h, z), .15, .15, DARK)
    p.export(20.0, 16, floor=0.0)


def shrub():
    """Low scrub clump, instanced over the dunes."""
    p = Part("shrub")
    for i in range(16):
        a, t = random.uniform(0, TAU), random.uniform(.25, .9)
        h, w = random.uniform(.35, .85), random.uniform(.05, .11)
        d, s = Vector((math.cos(a), 0, math.sin(a))), Vector((-math.sin(a), 0, math.cos(a)))
        b = d * random.uniform(0, .55)
        g = random.uniform(.75, 1.2)
        col = (0.062 * g, 0.074 * g, 0.036 * g)
        tip = b + d * t * .6 + Vector((0, h, 0))
        mid = b + d * t * .25 + Vector((0, h * .6, 0))
        p.add([b - s * w * .5, b + s * w * .5, mid + s * w, tip, mid - s * w], [(0, 1, 2, 3, 4)], col, CONC)
    p.export(.6, 16, floor=0.0)


bpy.ops.wm.read_factory_settings(use_empty=True)
BUILD = dict(engine=engine, vac=vac_engine, booster=booster, fin=grid_fin, ship=ship, flaps=flaps, tower=tower, carriage=carriage,
             arms=lambda: (arm(1), arm(-1)), mount=mount, site=site, town=town, shrub=shrub)
want = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
for k in want or BUILD:
    BUILD[k]()
