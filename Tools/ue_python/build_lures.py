# Pike Hunter - builds realistic fishing lure meshes with treble hooks (vertex colors, alpha = metallic mask; see build_fishing_assets.py):
#   /Game/Fishing/Visuals/SM_Lure_Jerkbait   11 cm silver-shad minnow with diving lip, glass eye, gill plate, two treble hooks.  sockets: Eye (line tie, nose), Mouth
#   /Game/Fishing/Visuals/SM_Lure_Spoon      7 cm cupped spoon (silver outside, gold inside) with split ring and a treble hook.   sockets: Eye
#   /Game/Fishing/Visuals/SM_Lure_Float      slim red/white bobber with stem.                                                     sockets: Line (top), Hook (bottom)
# Units cm; the lure's long axis is +X (nose at +X), up = +Z. Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import importlib.util
import math
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"
spec = importlib.util.spec_from_file_location("fa", BASE + "build_fishing_assets.py")
fa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fa)

STEEL = (0.80, 0.82, 0.84, 1.0)          # alpha 1 = polished metal
BRASS = (0.86, 0.68, 0.28, 0.45)


def log(m):
    unreal.log("[lures] " + str(m))


def vsub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def vadd(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def vmul(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def vdot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def vcross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def vnorm(a):
    l = math.sqrt(vdot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def swept_tube(b, pts, radius, color, n=6, taper_end=False):
    """Tube of constant (or tapering to a point) radius along a polyline, with parallel-transport frames."""
    rings = []
    prev_n = None
    for i, p in enumerate(pts):
        t = vnorm(vsub(pts[min(i + 1, len(pts) - 1)], pts[max(i - 1, 0)]))
        if prev_n is None:
            ref = (0.0, 0.0, 1.0) if abs(t[2]) < 0.9 else (1.0, 0.0, 0.0)
            nrm = vnorm(vcross(t, vcross(ref, t)))
        else:
            nrm = vnorm(vsub(prev_n, vmul(t, vdot(prev_n, t))))
        prev_n = nrm
        bi = vcross(t, nrm)
        r = radius * (1.0 - 0.85 * (i / float(len(pts) - 1))) if taper_end else radius
        ring = []
        for k in range(n):
            a = 2.0 * math.pi * k / n
            off = vadd(vmul(nrm, math.cos(a) * r), vmul(bi, math.sin(a) * r))
            ring.append((vadd(p, off), color))
        rings.append(ring)
    b.loft(rings)


def treble_hook(b, origin, scale=1.0, yaw=0.0):
    """Split ring, short shank and three barbed bends. origin = top of the ring."""
    ox, oy, oz = origin
    # split ring
    ring_pts = [(ox + math.cos(2 * math.pi * k / 14) * 0.28 * scale, oy, oz - 0.28 * scale + math.sin(2 * math.pi * k / 14) * 0.28 * scale) for k in range(15)]
    swept_tube(b, ring_pts, 0.05 * scale, STEEL, n=5)
    shank_top = (ox, oy, oz - 0.5 * scale)
    shank_bot = (ox, oy, oz - 1.5 * scale)
    swept_tube(b, [shank_top, shank_bot], 0.07 * scale, STEEL, n=6)
    for k in range(3):
        th = yaw + 2.0 * math.pi * k / 3.0
        d = (math.cos(th), math.sin(th), 0.0)
        pts = []
        R = 0.7 * scale
        for j in range(13):
            ph = 2.7 * j / 12.0
            r = R * math.sin(ph)
            z = -1.5 * scale - R * (1.0 - math.cos(ph))
            pts.append((ox + d[0] * r, oy + d[1] * r, oz + z))
        swept_tube(b, pts, 0.065 * scale, STEEL, n=5, taper_end=True)


def body_ring(cx, w, h, cz, colorfn, n=16):
    out = []
    for k in range(n):
        a = 2.0 * math.pi * k / n
        y = math.sin(a) * w
        z = cz + math.cos(a) * h
        out.append(((cx, y, z), colorfn(math.cos(a) * 0.5 + 0.5, math.sin(a))))
    return out


def build_jerkbait():
    b = fa.Builder()
    L = 12.0
    BACK = (0.07, 0.14, 0.20)
    FLANK = (0.72, 0.76, 0.78, 0.55)
    BELLY = (0.93, 0.93, 0.90, 0.35)
    RED = (0.62, 0.04, 0.03)

    def prof(t):
        # nose at t = 0 (x = +L/2) to tail at t = 1
        if t < 0.35:
            u = t / 0.35
            h = fa.lerp(0.45, 1.10, fa.smooth(u) ** 0.8)
            w = fa.lerp(0.35, 0.60, fa.smooth(u) ** 0.8)
        else:
            u = (t - 0.35) / 0.65
            h = fa.lerp(1.10, 0.24, u ** 1.2)
            w = fa.lerp(0.60, 0.14, u ** 1.2)
        return h, w

    def col(t):
        def f(back01, side):
            if 0.19 < t < 0.24:
                return RED + (0.0,)
            if abs(back01 - 0.42) < 0.05 and 0.25 < t < 0.95:
                return (0.28, 0.32, 0.36, 0.2)                       # lateral line
            c = fa.mix(BELLY[:3], FLANK[:3], fa.smooth(back01 * 1.7))
            c = fa.mix(c, BACK, fa.smooth((back01 - 0.58) * 3.2))
            a = fa.lerp(BELLY[3], FLANK[3], fa.smooth(back01 * 1.7))
            return (c[0], c[1], c[2], a * (1.0 - fa.smooth((back01 - 0.58) * 3.2)))
        return f
    rings = []
    stations = 26
    for i in range(stations + 1):
        t = i / float(stations)
        x = L / 2.0 - t * L
        h, w = prof(t)
        rings.append(body_ring(x, w, h, 0.0, col(t)))
    b.loft(rings)
    # eyes (glass): white ball with a black pupil on each side
    for sy in (-1.0, 1.0):
        ex, ez = L / 2.0 - 0.10 * L, 0.35
        ey = sy * prof(0.10)[1] * 0.92
        r = 0.42
        eye = []
        for j in range(6):
            ph = math.pi * j / 5.0
            eye.append([((ex + math.cos(ph) * 0.0, ey + sy * math.cos(ph) * r * 0.55, ez + math.sin(ph) * r * 0.0 + 0.0), (0.0, 0.0, 0.0)) for _ in range(1)])
        disc = lambda rad, dy: [(ex + math.cos(2 * math.pi * k / 12) * rad, ey + sy * dy, ez + math.sin(2 * math.pi * k / 12) * rad) for k in range(12)]
        fa.Builder.fin(b, disc(r, 0.18), (0.94, 0.94, 0.92, 0.0))
        fa.Builder.fin(b, disc(r * 0.55, 0.24), (0.01, 0.01, 0.01, 0.0))
    # diving lip (smoked plastic): a thin slanted plate under the nose
    lip = [(L / 2.0 - 0.3, -0.9, -0.5), (L / 2.0 - 0.3, 0.9, -0.5), (L / 2.0 + 1.5, 0.75, -1.6), (L / 2.0 + 1.5, -0.75, -1.6)]
    ids = [b.v(p, (0.22, 0.22, 0.26, 0.0)) for p in lip]
    b.quad(ids[0], ids[1], ids[2], ids[3])
    # line-tie eye (steel loop on the nose) and hooks
    swept_tube(b, [(L / 2.0 - 0.05 + math.cos(2 * math.pi * k / 12) * 0.22, 0.0, 0.20 + math.sin(2 * math.pi * k / 12) * 0.22 + 0.4) for k in range(13)], 0.05, STEEL, n=5)
    treble_hook(b, (0.6, 0.0, -0.55), 1.0, 0.2)
    treble_hook(b, (-L / 2.0 + 0.8, 0.0, -0.2), 0.85, 0.9)
    return b, [("Eye", (L / 2.0, 0.0, 0.7)), ("Mouth", (L / 2.0, 0.0, 0.0))]


def build_spoon():
    b = fa.Builder()
    L = 7.0
    OUT = (0.93, 0.93, 0.95, 0.45)
    rings = []
    for i in range(14):
        u = -1.0 + 2.0 * i / 13.0
        x = u * L / 2.0
        w = 1.75 * math.sqrt(max(0.02, 1.0 - u * u)) * (0.80 + 0.22 * (u + 1.0) / 2.0)      # wider towards the tail like a real spoon
        ring = []
        for k in range(14):
            a = 2.0 * math.pi * k / 14
            y = math.sin(a) * w
            cup = 0.55 * (math.sin(a) ** 2) * (w / 1.75) + 0.35 * u * u
            z = math.cos(a) * 0.09 + cup
            c = OUT if math.cos(a) < 0 else BRASS
            ring.append(((x, y, z), c))
        rings.append(ring)
    b.loft(rings)
    swept_tube(b, [(L / 2.0 - 0.1 + math.cos(2 * math.pi * k / 12) * 0.2, 0.0, 0.25 + math.sin(2 * math.pi * k / 12) * 0.2) for k in range(13)], 0.05, STEEL, n=5)
    treble_hook(b, (-L / 2.0 - 0.1, 0.0, 0.45), 0.95, 0.4)
    return b, [("Eye", (L / 2.0, 0.0, 0.45))]


def build_float():
    b = fa.Builder()
    WHITE = (0.94, 0.94, 0.92)
    RED = (0.86, 0.06, 0.04)
    rings = []
    for i in range(20):
        t = i / 19.0
        z = fa.lerp(-3.5, 6.5, t)
        r = 1.7 * math.sin(math.pi * (0.06 + 0.88 * t)) ** 0.9
        col = RED if t > 0.58 else WHITE
        if 0.54 < t < 0.60:
            col = (0.05, 0.05, 0.05)
        rings.append([((math.cos(2 * math.pi * k / 12) * r, math.sin(2 * math.pi * k / 12) * r, z), col) for k in range(12)])
    b.loft(rings)
    swept_tube(b, [(0.0, 0.0, 6.4), (0.0, 0.0, 9.5)], 0.16, (0.9, 0.5, 0.05), n=6)                 # antenna
    swept_tube(b, [(0.0, 0.0, -3.4), (0.0, 0.0, -4.8)], 0.12, STEEL, n=5)                          # bottom stem
    return b, [("Line", (0.0, 0.0, 9.6)), ("Hook", (0.0, 0.0, -4.9))]


def main():
    mat = unreal.EditorAssetLibrary.load_asset("%s/%s" % (fa.OUT, fa.MAT_NAME))
    mat = fa.build_material()            # rebuild: vertex alpha now drives metallic / roughness
    for name, fn in (("SM_Lure_Jerkbait", build_jerkbait), ("SM_Lure_Spoon", build_spoon), ("SM_Lure_Float", build_float)):
        b, s = fn()
        fa.to_static_mesh(b, fa.OUT, name, mat, s)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
