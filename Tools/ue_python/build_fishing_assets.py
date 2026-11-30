# Pike Hunter - builds the fishing visuals as procedural static meshes with VERTEX COLORS (one shared glossy material):
#   /Game/Fishing/Visuals/SM_Rod        rod + reel, origin at the grip end, +X along the rod, socket "Tip" at the rod tip, socket "Grip"
#   /Game/Fishing/Visuals/SM_Lure_Spoon, SM_Lure_Float
#   /Game/Fishing/Visuals/SM_Fish_<species>  (pike, perch, zander, carp, catfish), 100 cm long (nose at x = +50, tail at x = -50),
#                                            scale it by catch length / 100 at runtime; sockets "Mouth" (hook point) and "Tail"
#   /Game/Characters/Angler/SM_Angler_Cap    olive cap for the third-person mannequin (attach to the "head" socket)
#   /Game/Fishing/Visuals/M_VertexColor_Glossy (two-sided, base color = vertex color)
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed). Units: cm.
import math
import unreal

OUT = "/Game/Fishing/Visuals"
ANGLER_OUT = "/Game/Characters/Angler"
MAT_NAME = "M_VertexColor_Glossy"


def log(m):
    unreal.log("[fishing_assets] " + str(m))


# ---------------------------------------------------------------- small geometry kit
class Builder:
    def __init__(self):
        self.verts, self.tris, self.cols = [], [], []

    def v(self, p, c):
        self.verts.append(unreal.Vector(p[0], p[1], p[2]))
        self.cols.append(c)
        return len(self.verts) - 1

    def tri(self, a, b, c):
        self.tris.append(unreal.IntVector(a, b, c))

    def quad(self, a, b, c, d):
        self.tri(a, b, c)
        self.tri(a, c, d)

    def loft(self, rings, close_start=True, close_end=True):
        """rings: list of rings, each a list of (point, color); same point count. Builds a closed tube."""
        idx = [[self.v(p, c) for (p, c) in ring] for ring in rings]
        n = len(idx[0])
        for i in range(len(idx) - 1):
            for k in range(n):
                k2 = (k + 1) % n
                self.quad(idx[i][k], idx[i][k2], idx[i + 1][k2], idx[i + 1][k])
        for ring_i, do in ((0, close_start), (len(idx) - 1, close_end)):
            if not do:
                continue
            pts = [self.verts[j] for j in idx[ring_i]]
            cx = sum(p.x for p in pts) / n
            cy = sum(p.y for p in pts) / n
            cz = sum(p.z for p in pts) / n
            col = rings[ring_i][0][1]
            ci = self.v((cx, cy, cz), col)
            for k in range(n):
                k2 = (k + 1) % n
                if ring_i == 0:
                    self.tri(ci, idx[ring_i][k2], idx[ring_i][k])
                else:
                    self.tri(ci, idx[ring_i][k], idx[ring_i][k2])

    def fin(self, pts, color, thickness=0.0):
        """Flat fan fin from a convex-ish polygon (list of 3D points). Double sided material hides the back."""
        ids = [self.v(p, color) for p in pts]
        for i in range(1, len(ids) - 1):
            self.tri(ids[0], ids[i], ids[i + 1])

    def build(self):
        lists = unreal.GeometryScript_List
        mesh = unreal.DynamicMesh()
        mesh.add_vertices_to_mesh(lists.convert_array_to_vector_list(self.verts))
        mesh.add_triangles_to_mesh(lists.convert_array_to_triangle_list(self.tris))
        mesh.recompute_normals(unreal.GeometryScriptCalculateNormalsOptions())
        try:
            colors = lists.convert_array_to_color_list([unreal.LinearColor(c[0], c[1], c[2], (c[3] if len(c) > 3 else 0.0)) for c in self.cols])
            mesh.set_mesh_per_vertex_colors(colors)
        except Exception as e:
            log("vertex colors FAILED: %s" % e)
        return mesh


def lerp(a, b, t):
    return a + (b - a) * t


def mix(c1, c2, t):
    return (lerp(c1[0], c2[0], t), lerp(c1[1], c2[1], t), lerp(c1[2], c2[2], t))


def smooth(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3 - 2 * x)


def ring_pts(cx, cy, cz, rw, rh, n, colorfn):
    """Elliptical ring in the YZ plane at station x = cx; colorfn(angle01_from_back) -> rgb. Angle 0 = back (top)."""
    out = []
    for k in range(n):
        a = 2.0 * math.pi * k / n
        y = cy + math.sin(a) * rw
        z = cz + math.cos(a) * rh
        out.append(((cx, y, z), colorfn(abs(math.cos(a / 2.0)) if False else (math.cos(a) * 0.5 + 0.5), math.sin(a))))
    return out


# ---------------------------------------------------------------- material / asset plumbing
def ensure_dir(path):
    if not unreal.EditorAssetLibrary.does_directory_exist(path):
        unreal.EditorAssetLibrary.make_directory(path)


def build_material():
    path = "%s/%s" % (OUT, MAT_NAME)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(MAT_NAME, OUT, unreal.Material, unreal.MaterialFactoryNew())
    lib = unreal.MaterialEditingLibrary
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -600, 0)
    lib.connect_material_property(vc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # vertex ALPHA = metallic mask (0 = matte paint / skin, 1 = polished metal); roughness follows it: 0.62 matte -> 0.22 metal
    metal = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -420, 120)        # scene has no sky reflections: full metal renders black, so cap it
    lib.connect_material_expressions(vc, "A", metal, "A")
    metal_k = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 120)
    metal_k.set_editor_property("r", 0.5)
    lib.connect_material_expressions(metal_k, "", metal, "B")
    lib.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    rough_base = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 200)
    rough_base.set_editor_property("r", 0.62)
    rough_drop = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -420, 300)
    lib.connect_material_expressions(vc, "A", rough_drop, "A")
    drop_k = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 340)
    drop_k.set_editor_property("r", -0.40)
    lib.connect_material_expressions(drop_k, "", rough_drop, "B")
    rough = lib.create_material_expression(mat, unreal.MaterialExpressionAdd, -250, 240)
    lib.connect_material_expressions(rough_base, "", rough, "A")
    lib.connect_material_expressions(rough_drop, "", rough, "B")
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    # vertex alpha is 1; use the red-green-blue only. Slight specular from the default 0.5.
    mat.set_editor_property("two_sided", True)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("material " + path)
    return mat


def to_static_mesh(builder, folder, name, material, sockets=()):
    ensure_dir(folder)
    path = "%s/%s" % (folder, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    sm = unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/Plane", path)
    if sm is None:
        raise RuntimeError("could not create " + path)
    mesh = builder.build()
    opts = unreal.GeometryScriptCopyMeshToAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    enum_cls = unreal.GeometryScriptGenerateLightmapUVOptions
    off = [m for m in dir(enum_cls) if m.isupper() and "DO_NOT" in m]
    if off:
        opts.set_editor_property("generate_lightmap_u_vs", getattr(enum_cls, off[0]))
    opts.set_editor_property("replace_materials", True)
    opts.set_editor_property("new_materials", [material])
    opts.set_editor_property("new_material_slot_names", [unreal.Name("Main")])
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, sm, opts, unreal.GeometryScriptMeshWriteLOD(False, 0))
    body = sm.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    for sname, loc in sockets:
        try:
            sock = unreal.StaticMeshSocket(outer=sm)
            sock.set_editor_property("socket_name", sname)
            sock.set_editor_property("relative_location", unreal.Vector(*loc))
            sm.add_socket(sock)
        except Exception as e:
            log("socket %s on %s FAILED: %s" % (sname, name, e))
    unreal.EditorAssetLibrary.save_asset(path)
    log("saved %s (%d verts, %d tris, %d sockets)" % (path, len(builder.verts), len(builder.tris), len(sockets)))


# ---------------------------------------------------------------- rod
CORK = (0.62, 0.42, 0.22)
CARBON = (0.035, 0.04, 0.045)
METAL = (0.78, 0.8, 0.82)
RED_WRAP = (0.55, 0.05, 0.04)


def tube(b, path_fn, x0, x1, steps, radius_fn, color_fn, n=10):
    rings = []
    for i in range(steps + 1):
        x = lerp(x0, x1, i / float(steps))
        c = path_fn(x)
        r = radius_fn(x)
        col = color_fn(x)
        ring = []
        for k in range(n):
            a = 2.0 * math.pi * k / n
            ring.append(((c[0], c[1] + math.sin(a) * r, c[2] + math.cos(a) * r), col))
        rings.append(ring)
    b.loft(rings)


def build_rod():
    b = Builder()
    ROD_LEN = 240.0

    def bend(x):
        # gentle upward arc, more at the tip
        return (x, 0.0, 0.00022 * max(0.0, x - 40.0) ** 2)

    def blank_r(x):
        return lerp(1.15, 0.22, smooth((x - 30.0) / (ROD_LEN - 30.0)))

    tube(b, lambda x: (x, 0.0, 0.0), 0.0, 30.0, 6, lambda x: 1.7 if x > 3 else 1.4, lambda x: CORK)           # cork grip
    tube(b, bend, 30.0, ROD_LEN, 30, blank_r, lambda x: RED_WRAP if (int(x) % 40 < 3 and x > 40) else CARBON)    # blank, red thread wraps
    # reel seat + reel (hangs below the rod around x = 36)
    tube(b, lambda x: (x, 0.0, 0.0), 30.0, 44.0, 4, lambda x: 2.0, lambda x: METAL)
    rx, rz = 38.0, -6.5
    rings = []
    for i in range(7):
        y = lerp(-3.0, 3.0, i / 6.0)
        rings.append([((rx + math.sin(2 * math.pi * k / 14) * 4.6, y, rz + math.cos(2 * math.pi * k / 14) * 4.6), METAL if abs(y) < 2.4 else (0.15, 0.15, 0.16)) for k in range(14)])
    b.loft(rings)
    tube(b, lambda x: (x, 4.0, -3.0), 34.0, 41.0, 2, lambda x: 0.5, lambda x: (0.12, 0.12, 0.13), n=6)             # handle arm
    # guides: little rings of metal along the blank (flat discs standing up)
    for gx in (55.0, 85.0, 120.0, 160.0, 200.0, 236.0):
        c = bend(gx)
        r = blank_r(gx) + 1.0
        rings = []
        for i in range(3):
            xx = gx + (i - 1) * 0.5
            rings.append([((xx, c[1] + math.sin(2 * math.pi * k / 8) * 1.3, c[2] + r + 0.8 + math.cos(2 * math.pi * k / 8) * 1.3), METAL) for k in range(8)])
        b.loft(rings)
    tip = bend(ROD_LEN + 2.0)
    return b, [("Tip", (tip[0], tip[1], tip[2] + 1.0)), ("Grip", (12.0, 0.0, 0.0)), ("Reel", (rx, 0.0, rz))]


# ---------------------------------------------------------------- lures
def build_spoon():
    b = Builder()
    rings = []
    L = 7.0
    for i in range(10):
        t = i / 9.0
        x = lerp(-L / 2, L / 2, t)
        w = 1.6 * math.sin(math.pi * (0.12 + 0.82 * t)) ** 0.7
        h = 0.18
        rings.append([((x, math.sin(2 * math.pi * k / 8) * w, 0.9 * (t - 0.5) ** 2 * 4.0 + math.cos(2 * math.pi * k / 8) * h), mix((0.85, 0.86, 0.9), (0.95, 0.75, 0.25), t)) for k in range(8)])
    b.loft(rings)
    return b, [("Eye", (-L / 2, 0.0, 0.0)), ("Hook", (L / 2, 0.0, -0.5))]


def build_float():
    b = Builder()
    rings = []
    for i in range(14):
        t = i / 13.0
        z = lerp(-4.0, 6.0, t)
        r = 2.4 * math.sin(math.pi * (0.1 + 0.8 * t)) ** 0.8
        col = (0.9, 0.08, 0.06) if t > 0.5 else (0.95, 0.95, 0.95)
        rings.append([((math.cos(2 * math.pi * k / 10) * r, math.sin(2 * math.pi * k / 10) * r, z), col) for k in range(10)])
    b.loft(rings)
    return b, [("Line", (0.0, 0.0, 6.2)), ("Hook", (0.0, 0.0, -4.2))]


# ---------------------------------------------------------------- fish
FISH = {
    # per species: body height / width (fraction of length, max), position of max height, head taper, colors, patterns
    "pike": dict(h=0.080, w=0.060, peak=0.55, nose=0.10, tail=0.025,
                 back=(0.10, 0.19, 0.08), flank=(0.30, 0.38, 0.12), belly=(0.86, 0.84, 0.66), fin=(0.42, 0.34, 0.12),
                 pattern="spots", pat=(0.78, 0.76, 0.35), dorsal=(0.70, 0.84), anal=(0.72, 0.84), dorsal2=None, pec=(0.28, 0.32), tailfork=0.8, barbels=False),
    "perch": dict(h=0.155, w=0.075, peak=0.34, nose=0.12, tail=0.04,
                  back=(0.10, 0.17, 0.08), flank=(0.34, 0.42, 0.14), belly=(0.92, 0.88, 0.62), fin=(0.80, 0.22, 0.08),
                  pattern="bars", pat=(0.06, 0.10, 0.05), dorsal=(0.30, 0.52), anal=(0.62, 0.78), dorsal2=(0.56, 0.74), pec=(0.30, 0.34), tailfork=0.5, barbels=False),
    "zander": dict(h=0.105, w=0.062, peak=0.45, nose=0.09, tail=0.03,
                   back=(0.20, 0.22, 0.14), flank=(0.52, 0.52, 0.34), belly=(0.90, 0.88, 0.76), fin=(0.40, 0.40, 0.30),
                   pattern="blotch", pat=(0.12, 0.13, 0.08), dorsal=(0.34, 0.50), anal=(0.66, 0.80), dorsal2=(0.58, 0.76), pec=(0.27, 0.31), tailfork=0.6, barbels=False),
    "carp": dict(h=0.205, w=0.100, peak=0.40, nose=0.20, tail=0.05,
                 back=(0.30, 0.20, 0.06), flank=(0.66, 0.46, 0.14), belly=(0.92, 0.80, 0.50), fin=(0.52, 0.30, 0.08),
                 pattern="scales", pat=(0.85, 0.62, 0.22), dorsal=(0.32, 0.74), anal=(0.72, 0.82), dorsal2=None, pec=(0.30, 0.34), tailfork=0.55, barbels=True),
    "catfish": dict(h=0.095, w=0.115, peak=0.18, nose=0.12, tail=0.02,
                    back=(0.06, 0.07, 0.05), flank=(0.14, 0.14, 0.10), belly=(0.62, 0.60, 0.50), fin=(0.10, 0.10, 0.08),
                    pattern="mottle", pat=(0.24, 0.22, 0.12), dorsal=(0.22, 0.28), anal=(0.30, 0.86), dorsal2=None, pec=(0.20, 0.25), tailfork=0.2, barbels=True),
}
L = 100.0


def fish_profile(p, t):
    """(half height, half width) at t in 0 (nose) .. 1 (tail root)."""
    peak = p["peak"]
    if t < peak:
        u = t / peak
        s = smooth(u) ** 0.6                    # head gets deep quickly, then the body swells to its maximum
        hh = lerp(p["nose"] * p["h"] * 2.2, p["h"], s)
        ww = lerp(p["w"] * (0.9 if p["pattern"] in ("spots", "blotch") else 0.55), p["w"], s)   # duck-bill snout for pike / zander
    else:
        u = (t - peak) / (1.0 - peak)
        s = smooth(u) ** 1.5                    # stays thick, pinches into the tail stalk late
        hh = lerp(p["h"], p["tail"], s)
        ww = lerp(p["w"], p["tail"] * 0.8, s)
    return hh * L, ww * L


def fish_color(p, t, side, back01):
    """Vertex color: back -> flank -> belly gradient plus the species pattern. back01: 1 at the back, 0 at the belly."""
    c = mix(p["belly"], p["flank"], smooth(back01 * 1.6))
    c = mix(c, p["back"], smooth((back01 - 0.62) * 3.0))
    mid = 1.0 - abs(back01 - 0.5) * 2.0      # 1 on the flank line, 0 on the back/belly
    pat = p["pattern"]
    if pat == "bars":
        if 0.2 < t < 0.75 and int(t * 18) % 3 == 0 and back01 > 0.25:
            c = mix(c, p["pat"], 0.85 * smooth(back01 * 2.0))
    elif pat == "spots":
        if (int(t * 26) + (1 if side > 0 else 0)) % 3 == 0 and 0.12 < t < 0.9 and 0.3 < back01 < 0.85:
            c = mix(c, p["pat"], 0.8)
    elif pat == "blotch":
        if (int(t * 22) + (1 if side > 0 else 0)) % 4 == 0 and 0.2 < t < 0.85 and back01 > 0.5:
            c = mix(c, p["pat"], 0.7)
    elif pat == "scales":
        if (int(t * 30) % 2 == 0) and 0.25 < back01 < 0.9:
            c = mix(c, p["pat"], 0.35)
    elif pat == "mottle":
        if (int(t * 20) + (1 if side > 0 else 0)) % 3 == 0 and back01 > 0.3:
            c = mix(c, p["pat"], 0.6)
    return c


def build_fish(name):
    p = FISH[name]
    b = Builder()
    N = 14
    stations = 34
    rings = []
    # x runs from +L/2 (nose) to -L/2 (tail root at t = 1 maps to x = -L * 0.38)
    body_len = L * 0.82
    for i in range(stations + 1):
        t = i / float(stations)
        x = L / 2.0 - t * body_len
        hh, ww = fish_profile(p, t)
        cz = 0.0
        if t < 0.18 and name in ("pike", "zander"):
            cz = -hh * 0.2            # flat, slightly lowered snout
        ring = []
        for k in range(N):
            a = 2.0 * math.pi * k / N
            y = math.sin(a) * ww
            z = cz + math.cos(a) * hh
            back01 = math.cos(a) * 0.5 + 0.5
            ring.append(((x, y, z), fish_color(p, t, 1 if math.sin(a) > 0 else -1, back01)))
        rings.append(ring)
    b.loft(rings)

    def xat(t):
        return L / 2.0 - t * body_len

    def top(t):
        return fish_profile(p, t)[0]

    fc = tuple(min(1.0, c * 1.5 + 0.05) for c in p["fin"])
    # dorsal fins
    for spec, tall in ((p["dorsal"], 1.0), (p["dorsal2"], 0.8)):
        if not spec:
            continue
        t0, t1 = spec
        hgt = top(t0) * (0.9 if name == "perch" else 0.75) * tall
        if name == "catfish":
            hgt *= 0.8
        pts = [(xat(t0), 0.0, top(t0) * 0.95), (xat(lerp(t0, t1, 0.25)), 0.0, top(lerp(t0, t1, 0.25)) + hgt),
               (xat(lerp(t0, t1, 0.75)), 0.0, top(lerp(t0, t1, 0.75)) + hgt * 0.7), (xat(t1), 0.0, top(t1) * 0.95)]
        b.fin(pts, fc)
    # anal fin
    t0, t1 = p["anal"]
    ah = top(t0) * (0.55 if name != "catfish" else 0.4)
    b.fin([(xat(t0), 0.0, -top(t0) * 0.95), (xat(lerp(t0, t1, 0.3)), 0.0, -top(lerp(t0, t1, 0.3)) - ah),
           (xat(t1), 0.0, -top(t1) * 0.95)], fc)
    # pectoral fins (both sides)
    t0, t1 = p["pec"]
    for sy in (-1.0, 1.0):
        ww = fish_profile(p, t0)[1]
        b.fin([(xat(t0), sy * ww * 0.95, -top(t0) * 0.45), (xat(t1) - 4.0, sy * (ww + 7.0), -top(t0) * 0.9),
               (xat(t1), sy * ww * 0.95, -top(t1) * 0.35)], fc)
    # pelvic fins
    for sy in (-1.0, 1.0):
        t0 = 0.5
        ww = fish_profile(p, t0)[1]
        b.fin([(xat(t0), sy * ww * 0.5, -top(t0) * 0.95), (xat(t0 + 0.07), sy * (ww + 3.0), -top(t0) * 1.35),
               (xat(t0 + 0.11), sy * ww * 0.5, -top(t0) * 0.9)], fc)
    # tail fin (forked or rounded)
    tx = xat(1.0)
    th = max(top(0.97) * 1.0, 3.0)
    spread = th * (3.4 if p["tailfork"] > 0.4 else 3.0)
    notch = p["tailfork"]
    tail_len = L * 0.20
    b.fin([(tx, 0.0, th * 0.4), (tx - tail_len, 0.0, spread), (tx - tail_len * (1.0 - notch * 0.8), 0.0, 0.0),
           (tx - tail_len, 0.0, -spread), (tx, 0.0, -th * 0.4)], fc)
    # barbels (carp: 2, catfish: 6 long ones)
    if p["barbels"]:
        count = 2 if name == "carp" else 3
        for sy in (-1.0, 1.0):
            for j in range(count):
                length = 4.0 if name == "carp" else (12.0 + 8.0 * j)
                base = (xat(0.02 + 0.01 * j), sy * fish_profile(p, 0.03)[1] * 0.8, -top(0.03) * (0.2 + 0.25 * j))
                tip = (base[0] + length * 0.6, sy * (base[1] * 1.0 + length * 0.7) , base[2] - length * 0.15)
                b.fin([base, (base[0] + 0.3, base[1], base[2] + 0.5), tip], (0.1, 0.1, 0.08))
    # eyes: two tiny dark spheres as small flat fans on the head
    for sy in (-1.0, 1.0):
        t = 0.07
        hh, ww = fish_profile(p, t)
        ex, ey, ez = xat(t), sy * ww * 0.98, hh * 0.35
        r = 1.4 if name != "catfish" else 0.9
        b.fin([(ex + r, ey + sy * 0.15, ez), (ex, ey + sy * 0.2, ez + r), (ex - r, ey + sy * 0.15, ez), (ex, ey + sy * 0.2, ez - r)], (0.02, 0.02, 0.02))
    mouth_x = L / 2.0
    return b, [("Mouth", (mouth_x, 0.0, -fish_profile(p, 0.0)[0] * 0.2)), ("Tail", (tx - tail_len, 0.0, 0.0)), ("Belly", (xat(0.5), 0.0, -top(0.5)))]


# ---------------------------------------------------------------- angler cap
def build_cap():
    b = Builder()
    OLIVE = (0.16, 0.2, 0.09)
    DARK = (0.08, 0.1, 0.05)
    rings = []
    # dome: hemisphere radius 10.5, height 8
    R = 10.5
    for i in range(10):
        a = (math.pi / 2.0) * i / 9.0
        r = R * math.cos(a)
        z = 9.0 * math.sin(a)
        rings.append([((math.cos(2 * math.pi * k / 16) * r * 1.05, math.sin(2 * math.pi * k / 16) * r, z), OLIVE if i > 0 else DARK) for k in range(16)])
    b.loft(rings, close_start=False, close_end=True)
    # brim: a flat crescent in front (+X)
    brim = []
    for i in range(9):
        a = math.pi * (-0.5 + i / 8.0)
        brim.append((math.cos(a) * R * 1.05, math.sin(a) * R, 0.0))
    far = [(x * 1.0 + 8.0 * math.cos(math.atan2(y, x)), y * 1.45, -1.0) for (x, y, z) in brim]
    for i in range(8):
        b.quad(b.v(brim[i], DARK), b.v(far[i], DARK), b.v(far[i + 1], DARK), b.v(brim[i + 1], DARK))
    return b, [("Top", (0.0, 0.0, 9.0))]


def main():
    ensure_dir(OUT)
    ensure_dir(ANGLER_OUT)
    mat = build_material()
    b, s = build_rod()
    to_static_mesh(b, OUT, "SM_Rod", mat, s)
    b, s = build_spoon()
    to_static_mesh(b, OUT, "SM_Lure_Spoon", mat, s)
    b, s = build_float()
    to_static_mesh(b, OUT, "SM_Lure_Float", mat, s)
    for name in FISH:
        b, s = build_fish(name)
        to_static_mesh(b, OUT, "SM_Fish_" + name.capitalize(), mat, s)
    b, s = build_cap()
    to_static_mesh(b, ANGLER_OUT, "SM_Angler_Cap", mat, s)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
