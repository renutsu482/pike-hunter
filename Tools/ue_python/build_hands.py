# Pike Hunter - first-person gloved hands + jacket sleeves that GRIP the rod (static pose, rod-local coordinates).
#   /Game/Fishing/Visuals/SM_FP_Hand_R   right hand around the rear cork grip (x ~ 6..16), thumb up along the grip, forearm + sleeve going back (-X) and down-right
#   /Game/Fishing/Visuals/SM_FP_Hand_L   left hand around the blank in front of the foregrip (x ~ 52..60), forearm + sleeve going back and down-left
# Both meshes share the rod's coordinate frame: attach them at the SAME transform as the rod (+X forward along the rod, origin at the butt, +Z up).
# Glove = dark leather, sleeve = olive jacket, cuff = black rib. Vertex color material M_VertexColor_Glossy. Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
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

GLOVE = (0.14, 0.12, 0.10)
GLOVE_HI = (0.20, 0.17, 0.14)
SLEEVE = (0.09, 0.115, 0.06)
CUFF = (0.03, 0.03, 0.03)


def log(m):
    unreal.log("[hands] " + str(m))


def wrap_finger(b, x, r_rod, length_deg, start_deg, thick, color, side=1.0, taper=True):
    """A finger curling around the rod in the plane x = const (circle around the rod axis)."""
    R = r_rod + thick * 0.95
    pts = []
    n = 14
    for k in range(n + 1):
        a = math.radians(start_deg + length_deg * k / float(n))
        pts.append((x, side * math.sin(a) * R, math.cos(a) * R))
    swept_tube(b, pts, thick, color, n=7, taper_end=taper)


def palm(b, cx, cy, cz, sx, sy, sz, color):
    """Flattened ellipsoid as rings along X."""
    rings = []
    for i in range(10):
        t = i / 9.0
        x = cx + (t - 0.5) * 2.0 * sx
        s = math.sqrt(max(0.0, 1.0 - ((t - 0.5) * 2.0) ** 2))
        rings.append([((x, cy + math.sin(2 * math.pi * k / 14) * sy * s, cz + math.cos(2 * math.pi * k / 14) * sz * s), color) for k in range(14)])
    b.loft(rings)


def resample(pts, count):
    """Catmull-Rom through the control points, `count` samples."""
    n = len(pts)
    out = []
    for i in range(count):
        f = (n - 1) * i / float(count - 1)
        k = min(int(f), n - 2)
        t = f - k
        p0, p1, p2, p3 = pts[max(k - 1, 0)], pts[k], pts[k + 1], pts[min(k + 2, n - 1)]
        out.append(tuple(0.5 * ((2 * p1[j]) + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t * t + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t ** 3) for j in range(3)))
    return out


def sleeve(b, pts, r0, r1, color, cuff_len=0.0):
    """Jacket sleeve: smooth path, slightly flattened section, fabric folds near the wrist/elbow, ribbed flared cuff."""
    pts = resample(pts, 36)
    rings = []
    prev_n = None
    n = len(pts)
    for i, p in enumerate(pts):
        t = lures.vnorm(lures.vsub(pts[min(i + 1, n - 1)], pts[max(i - 1, 0)]))
        if prev_n is None:
            ref = (0.0, 0.0, 1.0) if abs(t[2]) < 0.9 else (0.0, 1.0, 0.0)
            nrm = lures.vnorm(lures.vcross(t, lures.vcross(ref, t)))
        else:
            nrm = lures.vnorm(lures.vsub(prev_n, lures.vmul(t, lures.vdot(prev_n, t))))
        prev_n = nrm
        bi = lures.vcross(t, nrm)
        u = i / float(n - 1)
        r = fa.lerp(r0, r1, u ** 0.8)
        in_cuff = u < cuff_len
        if in_cuff:
            # knitted rib: alternating ridges, slightly wider than the wrist
            r *= 1.06 + 0.035 * (1.0 if i % 2 == 0 else -1.0)
            col = CUFF
        else:
            # sleeve bunches up just past the cuff and fades out into small wrinkles
            fold = max(0.0, 1.0 - (u - cuff_len) / 0.35)
            r *= 1.0 + 0.10 * fold + 0.035 * math.sin(u * 61.0 + 0.7 * math.sin(u * 17.0))
            shade = 1.0 + 0.16 * math.sin(u * 61.0)
            col = (color[0] * shade, color[1] * shade, color[2] * shade)
        ring = []
        for k in range(16):
            a = 2.0 * math.pi * k / 16
            squash = 0.86                                  # arm section is not a perfect circle
            off = lures.vadd(lures.vmul(nrm, math.cos(a) * r), lures.vmul(bi, math.sin(a) * r * squash))
            ring.append((lures.vadd(p, off), col))
        rings.append(ring)
    b.loft(rings)


def build_right():
    b = fa.Builder()
    r_rod = 1.75
    x0 = 5.0
    # four fingers wrapped from the front-right of the grip under it (index nearest the reel)
    for k, (ln, th) in enumerate(((238, 1.0), (246, 1.05), (236, 0.98), (214, 0.88))):
        wrap_finger(b, x0 + 1.5 + k * 2.1, r_rod, ln, -35.0, th, GLOVE, side=1.0)
    # palm / back of hand lying on the right-top of the grip, knuckle bar
    palm(b, x0 + 5.6, 2.4, 1.6, 6.6, 3.1, 2.4, GLOVE_HI)
    swept_tube(b, [(x0 - 0.5, 3.2, 2.9), (x0 + 10.5, 3.2, 2.9)], 1.35, GLOVE_HI, n=8)
    # thumb along the top-left of the grip towards the reel
    swept_tube(b, [(x0 + 3.0, 1.0, 2.9), (x0 + 6.0, -0.4, 3.3), (x0 + 10.5, -1.0, 3.2), (x0 + 13.0, -1.0, 3.0)], 1.05, GLOVE, n=8, taper_end=True)
    # wrist + forearm + sleeve (goes back and down to the right, out of the view)
    path = [(x0 + 1.0, 3.2, 2.6), (x0 - 4.0, 4.6, 1.8), (x0 - 12.0, 8.0, -0.5), (x0 - 24.0, 14.0, -4.5), (x0 - 40.0, 24.0, -10.0)]
    sleeve(b, path, 2.4, 3.3, SLEEVE, cuff_len=0.16)
    return b, []


def build_left():
    b = fa.Builder()
    r_rod = 1.0
    x0 = 52.0
    for k, (ln, th) in enumerate(((246, 0.95), (250, 1.0), (240, 0.93), (220, 0.82))):
        wrap_finger(b, x0 + 1.4 + k * 2.0, r_rod, ln, 30.0, th, GLOVE, side=-1.0)
    palm(b, x0 + 5.2, -1.9, 1.3, 7.6, 3.5, 2.7, GLOVE_HI)
    swept_tube(b, [(x0 + 0.5, -2.4, 2.2), (x0 + 9.0, -2.4, 2.2)], 1.25, GLOVE_HI, n=8)
    swept_tube(b, [(x0 + 9.0, 0.6, 1.8), (x0 + 5.0, 1.3, 2.4), (x0 + 1.5, 1.0, 1.9), (x0 - 1.5, 0.5, 1.2)], 1.0, GLOVE, n=8, taper_end=True)
    path = [(x0 + 1.0, -2.8, 1.6), (x0 - 5.0, -6.0, 0.0), (x0 - 14.0, -14.0, -3.0), (x0 - 26.0, -28.0, -8.0), (x0 - 40.0, -48.0, -15.0)]
    sleeve(b, path, 2.3, 3.1, SLEEVE, cuff_len=0.16)
    return b, []


def main():
    mat = unreal.EditorAssetLibrary.load_asset("%s/%s" % (fa.OUT, fa.MAT_NAME))
    if mat is None:
        mat = fa.build_material()
    b, s = build_right()
    fa.to_static_mesh(b, fa.OUT, "SM_FP_Hand_R", mat, s)
    b, s = build_left()
    fa.to_static_mesh(b, fa.OUT, "SM_FP_Hand_L", mat, s)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
