# Pike Hunter - realistic fish meshes v2 (SM_Fish_Pike / Perch / Zander / Carp / Catfish) + wet fish material M_Fish.
# Differences from v1: per-species side profiles (spline through control points: separate dorsal / ventral heights and half width), asymmetric
# cross sections, ~2x the resolution, mouth line + jaw, gill covers, glass eyes with iris, fins built from RAYS (dark rays between lighter membrane),
# stronger species patterns (pike bean spots, perch bars, zander saddles + dotted dorsals, carp scale rows, catfish blotches).
# 100 cm long, nose at +50 (x), tail at -50, +Z up. Sockets: Mouth, Tail, Belly. Vertex color = skin color (alpha unused). Material M_Fish adds a procedural scale
# pattern (voronoi on local position) and a wet roughness. Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import importlib.util
import math
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


fa = load("fa", BASE + "build_fishing_assets.py")
lures = load("lures", BASE + "build_lures.py")
swept_tube = lures.swept_tube
OUT = fa.OUT
L = 100.0
BODY_LEN = 82.0
N = 30                     # ring points
STATIONS = 70


def log(m):
    unreal.log("[fish_v2] " + str(m))


# ------------------------------------------------------------------ species data
# profile rows: (t, top, bottom, half_width) as fractions of L; t = 0 nose .. 1 tail root
SPECIES = {
    "pike": dict(
        prof=[(0.00, .012, .012, .012), (0.05, .025, .020, .028), (0.12, .040, .032, .045), (0.22, .060, .048, .060), (0.40, .072, .056, .062),
              (0.60, .074, .058, .058), (0.80, .060, .050, .046), (0.93, .030, .026, .024), (1.00, .026, .024, .020)],
        back=(0.06, 0.09, 0.03), flank=(0.30, 0.31, 0.08), belly=(0.86, 0.82, 0.60), fin=(0.62, 0.42, 0.16), spot=(0.80, 0.76, 0.38),
        eye=0.020, eye_t=0.115, jaw=0.20, dorsal=[(0.70, 0.84, 0.060)], anal=(0.72, 0.84, 0.045), pelvic=(0.52, 0.045), pect=(0.24, 0.09), tail=dict(span=0.17, fork=0.45, len=0.18),
        barbels=0),
    "perch": dict(
        prof=[(0.00, .015, .014, .014), (0.05, .040, .030, .030), (0.12, .075, .060, .045), (0.25, .110, .090, .060), (0.40, .125, .095, .062),
              (0.60, .105, .080, .055), (0.80, .060, .048, .036), (0.93, .030, .028, .022), (1.00, .028, .026, .018)],
        back=(0.08, 0.13, 0.06), flank=(0.50, 0.52, 0.14), belly=(0.93, 0.90, 0.62), fin=(1.0, 0.36, 0.08), spot=(0.04, 0.07, 0.03),
        eye=0.026, eye_t=0.105, jaw=0.10, dorsal=[(0.26, 0.52, 0.085), (0.54, 0.74, 0.060)], anal=(0.66, 0.78, 0.040), pelvic=(0.38, 0.065), pect=(0.23, 0.08), tail=dict(span=0.15, fork=0.30, len=0.17),
        barbels=0),
    "zander": dict(
        prof=[(0.00, .014, .013, .013), (0.05, .030, .024, .028), (0.12, .055, .042, .044), (0.25, .078, .062, .056), (0.42, .088, .064, .058),
              (0.62, .078, .060, .052), (0.82, .050, .042, .036), (0.93, .028, .026, .022), (1.00, .026, .024, .018)],
        back=(0.17, 0.19, 0.10), flank=(0.46, 0.46, 0.30), belly=(0.90, 0.88, 0.78), fin=(0.48, 0.46, 0.32), spot=(0.10, 0.11, 0.07),
        eye=0.030, eye_t=0.100, jaw=0.18, dorsal=[(0.32, 0.50, 0.060), (0.56, 0.76, 0.050)], anal=(0.66, 0.80, 0.040), pelvic=(0.42, 0.055), pect=(0.24, 0.08), tail=dict(span=0.14, fork=0.45, len=0.18),
        barbels=0),
    "carp": dict(
        prof=[(0.00, .020, .020, .018), (0.06, .060, .048, .042), (0.14, .105, .085, .065), (0.30, .150, .120, .080), (0.45, .160, .125, .082),
              (0.62, .135, .105, .072), (0.80, .075, .062, .045), (0.93, .040, .036, .030), (1.00, .036, .034, .026)],
        back=(0.34, 0.22, 0.06), flank=(0.90, 0.62, 0.18), belly=(0.96, 0.84, 0.52), fin=(0.60, 0.30, 0.10), spot=(0.85, 0.62, 0.22),
        eye=0.020, eye_t=0.12, jaw=0.06, dorsal=[(0.30, 0.74, 0.085)], anal=(0.70, 0.82, 0.050), pelvic=(0.50, 0.070), pect=(0.27, 0.10), tail=dict(span=0.17, fork=0.60, len=0.19),
        barbels=2),
    "catfish": dict(
        prof=[(0.00, .022, .018, .036), (0.06, .040, .030, .075), (0.12, .055, .040, .090), (0.22, .070, .050, .085), (0.38, .072, .052, .070),
              (0.60, .060, .046, .056), (0.80, .040, .034, .040), (0.93, .026, .024, .026), (1.00, .024, .022, .020)],
        back=(0.04, 0.05, 0.03), flank=(0.12, 0.12, 0.07), belly=(0.64, 0.60, 0.44), fin=(0.09, 0.09, 0.06), spot=(0.22, 0.20, 0.10),
        eye=0.014, eye_t=0.115, jaw=0.14, dorsal=[(0.22, 0.28, 0.035)], anal=(0.34, 0.96, 0.050), pelvic=(0.58, 0.040), pect=(0.20, 0.07), tail=dict(span=0.09, fork=0.10, len=0.13),
        barbels=6),
}


def catmull(rows, t, col):
    """Catmull-Rom interpolation of column col of rows[(t, a, b, c)] at t."""
    n = len(rows)
    if t <= rows[0][0]:
        return rows[0][col]
    if t >= rows[-1][0]:
        return rows[-1][col]
    i = 0
    while i < n - 2 and t > rows[i + 1][0]:
        i += 1
    p0 = rows[max(i - 1, 0)]
    p1, p2 = rows[i], rows[i + 1]
    p3 = rows[min(i + 2, n - 1)]
    u = (t - p1[0]) / max(1e-6, (p2[0] - p1[0]))
    a, b, c, d = p0[col], p1[col], p2[col], p3[col]
    return 0.5 * ((2 * b) + (-a + c) * u + (2 * a - 5 * b + 4 * c - d) * u * u + (-a + 3 * b - 3 * c + d) * u ** 3)


def hash01(a, b=0):
    s = math.sin(a * 12.9898 + b * 78.233) * 43758.5453
    return s - math.floor(s)


def sm(x):
    return fa.smooth(x)


def skin_color(sp, name, t, ang_back01, side):
    """Skin color at body station t and cross-section height (0 = belly, 1 = back)."""
    back, flank, belly = sp["back"], sp["flank"], sp["belly"]
    c = fa.mix(belly, flank, sm(ang_back01 * 1.7))
    c = fa.mix(c, back, sm((ang_back01 - 0.60) * 3.4))
    spot = sp["spot"]
    mid = 1.0 - abs(ang_back01 - 0.5) * 2.0
    if name == "pike":
        # rows of cream bean spots on the flank, bigger forward, fading to the back; head is mottled
        if 0.22 < t < 0.95 and 0.32 < ang_back01 < 0.82:
            cell = int(t * 28.0 + (3.0 if side > 0 else 0.0))
            row = int(ang_back01 * 9.0)
            if (cell + row) % 3 == 0 and hash01(cell, row) > 0.25:
                c = fa.mix(c, spot, 0.85)
        if t < 0.20 and hash01(int(t * 60), int(ang_back01 * 12)) > 0.78:
            c = fa.mix(c, back, 0.5)
    elif name == "perch":
        # six dark vertical bars from the back down to the belly line, plus orange tint on the lower flank
        bars = [0.30, 0.38, 0.46, 0.54, 0.62, 0.70]
        for b0 in bars:
            if abs(t - b0) < 0.017 and ang_back01 > 0.30:
                c = fa.mix(c, spot, 0.9 * sm(ang_back01 * 1.8))
        if ang_back01 < 0.35:
            c = fa.mix(c, (0.93, 0.88, 0.55), 0.25)
    elif name == "zander":
        for b0 in (0.30, 0.40, 0.50, 0.60, 0.70, 0.80):
            if abs(t - b0) < 0.02 and ang_back01 > 0.45:
                c = fa.mix(c, spot, 0.55 * sm((ang_back01 - 0.4) * 3.0))
        if ang_back01 > 0.7 and hash01(int(t * 80), int(ang_back01 * 10)) > 0.85:
            c = fa.mix(c, spot, 0.5)
    elif name == "carp":
        # darker scale edges: rows of diamonds
        r = int(ang_back01 * 13.0)
        cell = int(t * 30.0 + (0.5 if r % 2 else 0.0))
        if ang_back01 > 0.28 and (cell + r) % 2 == 0:
            c = fa.mix(c, spot, 0.30)
    elif name == "catfish":
        if hash01(int(t * 40), int(ang_back01 * 9) + (7 if side > 0 else 0)) > 0.62:
            c = fa.mix(c, spot, 0.8)
        if ang_back01 < 0.45 and hash01(int(t * 30), int(ang_back01 * 8)) > 0.7:
            c = fa.mix(c, (0.30, 0.28, 0.16), 0.5)
    # gill cover edge, lateral line and mouth line
    if 0.205 < t < 0.222:
        c = fa.mix(c, (c[0] * 0.45, c[1] * 0.4, c[2] * 0.35), 0.8 * (1.0 - abs(ang_back01 - 0.45) * 1.2 if ang_back01 > 0.2 else 0.0))
    if name != "catfish" and abs(ang_back01 - 0.46) < 0.035 and 0.24 < t < 0.97:
        c = fa.mix(c, (c[0] * 0.6, c[1] * 0.6, c[2] * 0.55), 0.55)
    return c


# ------------------------------------------------------------------ geometry
def body_rings(sp, name):
    rows = sp["prof"]
    rings = []
    for i in range(STATIONS + 1):
        u = i / float(STATIONS)
        t = u ** 1.35                       # denser stations towards the head
        x = L / 2.0 - t * BODY_LEN
        top = catmull(rows, t, 1) * L
        bot = catmull(rows, t, 2) * L
        w = catmull(rows, t, 3) * L
        ring = []
        for k in range(N):
            a = 2.0 * math.pi * k / N
            ca, sa = math.cos(a), math.sin(a)
            hh = top if ca >= 0 else bot
            y = math.copysign(abs(sa) ** 0.85, sa) * w
            z = ca * hh
            # lower jaw is slightly shorter / the mouth sits a bit under the snout tip
            if t < sp["jaw"] and ca < -0.2:
                shrink = 1.0 - 0.5 * (1.0 - t / max(sp["jaw"], 1e-3)) ** 2
                y *= shrink
            back01 = 0.5 + 0.5 * ca
            ring.append(((x, y, z), skin_color(sp, name, t, back01, 1 if sa > 0 else -1)))
        rings.append(ring)
    return rings


def fin_membrane(b, base_pts, tip_pts, color_mem, color_ray, ray_w=0.5):
    """Fin made of rays: membrane quads between rays, thin dark ray quads on top. base_pts/tip_pts: matching lists (len >= 3)."""
    n = len(base_pts)
    for i in range(n - 1):
        a0, a1, t0, t1 = base_pts[i], base_pts[i + 1], tip_pts[i], tip_pts[i + 1]
        ids = [b.v(p, color_mem) for p in (a0, a1, t1, t0)]
        b.quad(ids[0], ids[1], ids[2], ids[3])
    for i in range(n):
        a, t = base_pts[i], tip_pts[i]
        d = (t[0] - a[0], t[1] - a[1], t[2] - a[2])
        dl = math.sqrt(d[0] ** 2 + d[1] ** 2 + d[2] ** 2) or 1.0
        # thin quad perpendicular to the fin surface normal-ish: use a small offset along +/- the side axis
        off = (0.0, 0.0, 0.0)
        side = (0.0, 1.0, 0.0) if abs(d[1]) < 0.7 * dl else (0.0, 0.0, 1.0)
        o = (side[0] * 0.0, side[1] * 0.0, side[2] * 0.0)
        e = ray_w * 0.5
        s = (-d[2], 0.0, d[0])                          # in-plane normal for fins in the XZ plane
        sl = math.sqrt(s[0] ** 2 + s[2] ** 2) or 1.0
        s = (s[0] / sl * e, 0.0, s[2] / sl * e)
        if abs(d[1]) > 0.6 * dl:                         # fins in the XY plane (pectoral/pelvic)
            s = (-d[1] / dl * e, d[0] / dl * e, 0.0)
        p = [(a[0] + s[0], a[1] + s[1], a[2] + s[2]), (a[0] - s[0], a[1] - s[1], a[2] - s[2]), (t[0] - s[0], t[1] - s[1], t[2] - s[2]), (t[0] + s[0], t[1] + s[1], t[2] + s[2])]
        ids = [b.v(q, color_ray) for q in p]
        b.quad(ids[0], ids[1], ids[2], ids[3])


def fin_xz(b, sp, x_a, x_b, base_z0, base_z1, height, color, rays=9, concave=0.25, lean=0.35):
    """Fin in the XZ plane. base from x_a..x_b along the body surface (z given by base_z0/base_z1), rises to 'height' (+ for dorsal, - for ventral)."""
    mem = fa.mix(color, (0.9, 0.88, 0.8), 0.12)
    ray = (color[0] * 0.45, color[1] * 0.40, color[2] * 0.35)
    base_pts, tip_pts = [], []
    for i in range(rays):
        u = i / float(rays - 1)
        x = fa.lerp(x_a, x_b, u)
        bz = fa.lerp(base_z0, base_z1, u)
        # outline: highest near the front (lean), concave trailing edge
        prof = (1.0 - u) ** (1.0 - lean) if u < 1.0 else 0.0
        h = height * (0.25 + 0.75 * math.sin(math.pi * min(1.0, u * 0.9 + 0.1)) ** 0.8) * (1.0 - concave * u * u)
        base_pts.append((x, 0.0, bz))
        tip_pts.append((x - 1.5 * u, 0.0, bz + h))
    fin_membrane(b, base_pts, tip_pts, mem, ray)


def build_fish(name):
    sp = SPECIES[name]
    b = fa.Builder()
    b.loft(body_rings(sp, name))

    def xat(t):
        return L / 2.0 - t * BODY_LEN

    def top(t):
        return catmull(sp["prof"], t, 1) * L

    def bot(t):
        return catmull(sp["prof"], t, 2) * L

    def wid(t):
        return catmull(sp["prof"], t, 3) * L

    fc = sp["fin"]
    # dorsal fins
    for (t0, t1, hgt) in sp["dorsal"]:
        fin_xz(b, sp, xat(t0), xat(t1), top(t0) * 0.96, top(t1) * 0.96, hgt * L * 0.62, fc, rays=10)
    # anal fin
    t0, t1, hgt = sp["anal"]
    fin_xz(b, sp, xat(t0), xat(t1), -bot(t0) * 0.96, -bot(t1) * 0.96, -hgt * L * 0.62, fc, rays=10, concave=0.15)
    # pectoral and pelvic fins (both sides), thin fans in the horizontal-ish plane
    for sy in (-1.0, 1.0):
        t, ln = sp["pect"]
        bx, bz = xat(t), -bot(t) * 0.35
        base_pts, tip_pts = [], []
        for i in range(8):
            u = i / 7.0
            ang = math.radians(fa.lerp(-35.0, 50.0, u))
            base_pts.append((bx - u * 2.2, sy * wid(t) * 0.92, bz))
            tip_pts.append((bx - u * 2.2 - math.cos(ang) * ln * L, sy * (wid(t) + ln * L * 0.55), bz - math.sin(ang) * ln * L * 0.4))
        fin_membrane(b, base_pts, tip_pts, fa.mix(fc, (0.9, 0.88, 0.8), 0.12), (fc[0] * 0.45, fc[1] * 0.4, fc[2] * 0.35))
        t, ln = sp["pelvic"]
        bx, bz = xat(t), -bot(t) * 0.97
        base_pts, tip_pts = [], []
        for i in range(6):
            u = i / 5.0
            base_pts.append((bx - u * 2.0, sy * wid(t) * 0.5, bz))
            tip_pts.append((bx - 4.0 - u * 3.0, sy * (wid(t) * 0.5 + ln * L * 0.6), bz - ln * L * (0.7 + 0.3 * math.sin(math.pi * u))))
        fin_membrane(b, base_pts, tip_pts, fa.mix(fc, (0.9, 0.88, 0.8), 0.12), (fc[0] * 0.45, fc[1] * 0.4, fc[2] * 0.35))
    # tail fin (forked): two lobes joined at the peduncle
    tx = xat(1.0)
    tl = sp["tail"]
    span = tl["span"] * L * 0.78
    tlen = tl["len"] * L * 0.8
    notch = tl["fork"]
    base_pts, tip_pts = [], []
    for i in range(13):
        u = i / 12.0
        z = fa.lerp(-1.0, 1.0, u)
        base_pts.append((tx, 0.0, z * top(1.0) * 0.8))
        reach = tlen * (1.0 - notch * (1.0 - abs(z)) ** 1.6)
        tip_pts.append((tx - reach, 0.0, z * span))
    fin_membrane(b, base_pts, tip_pts, fa.mix(fc, (0.9, 0.88, 0.8), 0.12), (fc[0] * 0.45, fc[1] * 0.4, fc[2] * 0.35), ray_w=0.45)
    # glass eyes: white-gold ring, dark pupil (small discs standing on the head sides)
    for sy in (-1.0, 1.0):
        t = sp["eye_t"]
        ex = xat(t)
        ey = sy * wid(t) * 0.97
        ez = top(t) * 0.38
        r = sp["eye"] * L
        def disc(rad, dy, col, n=14):
            return b.fin([(ex + math.cos(2 * math.pi * k / n) * rad, ey + sy * dy, ez + math.sin(2 * math.pi * k / n) * rad) for k in range(n)], col)
        disc(r * 1.12, 0.05, (0.10, 0.09, 0.06))
        disc(r * 1.05, 0.12, (0.83, 0.72, 0.30) if name != "catfish" else (0.55, 0.50, 0.30))
        disc(r * 0.62, 0.20, (0.01, 0.01, 0.01))
        disc(r * 0.18, 0.26, (0.9, 0.9, 0.9))
    # mouth interior hint: a dark thin quad along the lip line
    mw = wid(0.06) * 0.9
    mouth = [b.v(p, (0.12, 0.03, 0.03)) for p in ((xat(0.0) - 0.2, -mw, -bot(0.0) * 0.1), (xat(0.0) - 0.2, mw, -bot(0.0) * 0.1), (xat(0.07), mw * 1.9, -bot(0.07) * 0.12), (xat(0.07), -mw * 1.9, -bot(0.07) * 0.12))]
    b.quad(mouth[0], mouth[1], mouth[2], mouth[3])
    # barbels
    nb = sp["barbels"]
    if nb:
        for sy in (-1.0, 1.0):
            for j in range(nb // 2):
                length = 4.0 if name == "carp" else (10.0 + 9.0 * j)
                base = (xat(0.015 + 0.012 * j), sy * wid(0.03) * (0.7 + 0.1 * j), -bot(0.03) * (0.15 + 0.25 * j))
                pts = [base, (base[0] + length * 0.35, base[1] + sy * length * 0.35, base[2] - 0.6), (base[0] + length * 0.7, base[1] + sy * length * 0.7, base[2] - 1.6), (base[0] + length, base[1] + sy * length * 0.85, base[2] - 3.2)]
                swept_tube(b, pts, 0.18, (0.08, 0.08, 0.06), n=5, taper_end=True)
    return b, [("Mouth", (xat(0.0), 0.0, -bot(0.0) * 0.2)), ("Tail", (tx - tlen, 0.0, 0.0)), ("Belly", (xat(0.5), 0.0, -bot(0.5)))]


# ------------------------------------------------------------------ material
def build_fish_material():
    name = "M_Fish"
    path = "%s/%s" % (OUT, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, OUT, unreal.Material, unreal.MaterialFactoryNew())
    lib = unreal.MaterialEditingLibrary
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -900, 0)
    base_out = vc
    try:
        pos = lib.create_material_expression(mat, unreal.MaterialExpressionLocalPosition, -900, 250)
        noise = lib.create_material_expression(mat, unreal.MaterialExpressionNoise, -700, 250)
        noise.set_editor_property("scale", 0.9)
        noise.set_editor_property("quality", 1)
        noise.set_editor_property("noise_function", unreal.NoiseFunction.NOISEFUNCTION_VORONOI_ALU)
        noise.set_editor_property("output_min", 0.0)
        noise.set_editor_property("output_max", 1.0)
        lib.connect_material_expressions(pos, "", noise, "Position")
        lo = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, 400)
        lo.set_editor_property("r", 0.80)
        hi = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, 460)
        hi.set_editor_property("r", 1.18)
        lerp_n = lib.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -500, 350)
        lib.connect_material_expressions(lo, "", lerp_n, "A")
        lib.connect_material_expressions(hi, "", lerp_n, "B")
        lib.connect_material_expressions(noise, "", lerp_n, "Alpha")
        mul = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 100)
        lib.connect_material_expressions(vc, "", mul, "A")
        lib.connect_material_expressions(lerp_n, "", mul, "B")
        base_out = mul
        # roughness varies a little with the scale cells (wet, glossy skin)
        r_k = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 520)
        r_k.set_editor_property("r", 0.22)
        r_mul = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 520)
        lib.connect_material_expressions(noise, "", r_mul, "A")
        lib.connect_material_expressions(r_k, "", r_mul, "B")
        r_base = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 600)
        r_base.set_editor_property("r", 0.24)
        r_add = lib.create_material_expression(mat, unreal.MaterialExpressionAdd, -120, 560)
        lib.connect_material_expressions(r_base, "", r_add, "A")
        lib.connect_material_expressions(r_mul, "", r_add, "B")
        lib.connect_material_property(r_add, "", unreal.MaterialProperty.MP_ROUGHNESS)
        log("scale pattern nodes created")
    except Exception as e:
        log("procedural scale pattern skipped: %s" % e)
        rough = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 300)
        rough.set_editor_property("r", 0.30)
        lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(base_out, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mat.set_editor_property("two_sided", True)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("material " + path)
    return mat


def main():
    unreal.EditorAssetLibrary.make_directory(OUT)
    mat = build_fish_material()
    for name in SPECIES:
        b, s = build_fish(name)
        fa.to_static_mesh(b, OUT, "SM_Fish_" + name.capitalize(), mat, s)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
