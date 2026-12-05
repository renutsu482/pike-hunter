# Pike Hunter - realistic casting rod parts (v2): detailed handle with a low-profile BAITCASTER reel on top, and eight blank segments with real guides.
#   /Game/Fishing/Visuals/SM_Rod_Handle        butt cap, split cork grip, metal reel seat, baitcaster reel (side plates, spool, star drag, handle + knob), foregrip.
#                                              x = 0..45 (+X forward), sockets "Reel" (reel center), "SegStart" (x = 45)
#   /Game/Fishing/Visuals/SM_Rod_Seg_0 .. 7    eight blank pieces, 24.4 cm each, tapering, each with a wire guide: ring + two legs + thread wraps.  socket "End" (x = 24.4)
#   /Game/Fishing/Visuals/SM_SplashRing, SM_Droplet, SM_BiteMarker   effect meshes (unchanged)
# Guides sit on TOP of the blank (casting rod): the line runs through the rings. Vertex alpha = metallic mask. Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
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
lures = load("lures", BASE + "build_lures.py")          # swept_tube helper
swept_tube = lures.swept_tube

HANDLE_LEN = 45.0
ROD_LEN = 240.0
SEGMENTS = 8
SEG_LEN = (ROD_LEN - HANDLE_LEN) / SEGMENTS
CARBON = (0.030, 0.034, 0.040, 0.15)
CORK_LIGHT = (0.70, 0.50, 0.28)
CORK_DARK = (0.50, 0.34, 0.18)
RUBBER = (0.02, 0.02, 0.022)
STEEL = (0.80, 0.82, 0.84, 0.6)
ANODIZED = (0.50, 0.04, 0.04, 0.6)             # dark red reel plates
GOLD = (0.85, 0.66, 0.22, 0.6)
THREAD = (0.55, 0.05, 0.04)


def log(m):
    unreal.log("[rod_v2] " + str(m))


def blank_radius(x_global):
    return fa.lerp(1.00, 0.17, fa.smooth((x_global - 30.0) / (ROD_LEN - 30.0)) ** 0.9)


def axial_tube(b, x0, x1, steps, radius_fn, color_fn, n=14):
    rings = []
    for i in range(steps + 1):
        x = fa.lerp(x0, x1, i / float(steps))
        c = color_fn(x)
        r = radius_fn(x)
        rings.append([((x, math.sin(2 * math.pi * k / n) * r, math.cos(2 * math.pi * k / n) * r), c) for k in range(n)])
    b.loft(rings)


def disc_y(b, cx, cy, cz, radius, thick, color, n=20):
    """Disc whose axis is Y (reel plates / spool flanges)."""
    rings = []
    for dy in (-thick / 2.0, thick / 2.0):
        rings.append([((cx + math.cos(2 * math.pi * k / n) * radius, cy + dy, cz + math.sin(2 * math.pi * k / n) * radius), color) for k in range(n)])
    b.loft(rings)


def cyl_y(b, cx, y0, y1, cz, radius, color, n=16):
    rings = []
    for y in (y0, y1):
        rings.append([((cx + math.cos(2 * math.pi * k / n) * radius, y, cz + math.sin(2 * math.pi * k / n) * radius), color) for k in range(n)])
    b.loft(rings)


def build_handle():
    b = fa.Builder()
    # rear butt cap (rubber), rear cork grip with grain bands, then the metal reel seat, then the foregrip
    axial_tube(b, -1.5, 0.0, 2, lambda x: 1.45 + 0.1 * (x + 1.5) / 1.5, lambda x: RUBBER)
    axial_tube(b, 0.0, 24.0, 24, lambda x: 1.55 + 0.20 * math.sin(math.pi * x / 24.0), lambda x: fa.mix(CORK_DARK, CORK_LIGHT, 0.5 + 0.5 * math.sin(x * 2.1)))
    axial_tube(b, 24.0, 38.0, 6, lambda x: 1.30, lambda x: STEEL)                                      # reel seat hood
    axial_tube(b, 38.0, HANDLE_LEN, 6, lambda x: fa.lerp(1.45, 1.05, (x - 38.0) / 7.0), lambda x: fa.mix(CORK_DARK, CORK_LIGHT, 0.5 + 0.5 * math.sin(x * 2.6)))   # foregrip
    # baitcaster: foot, frame, side plates, spool, star drag, handle with knob, thumb bar
    rx, rz = 33.0, 4.3
    swept_tube(b, [(rx, 0.0, 1.2), (rx, 0.0, rz - 1.6)], 0.9, STEEL, n=8)                              # reel foot
    cyl_y(b, rx, -2.6, 2.6, rz, 2.45, (0.10, 0.10, 0.11, 0.5))                                         # frame / body
    disc_y(b, rx, -2.75, rz, 2.85, 0.5, ANODIZED)                                                      # left plate
    disc_y(b, rx, 2.75, rz, 2.85, 0.5, ANODIZED)                                                       # right plate
    swept_tube(b, [(rx - 3.3, 0.0, rz + 2.6), (rx + 2.3, 0.0, rz + 2.9)], 0.45, (0.08, 0.08, 0.09, 0.4), n=6)      # thumb bar on top
    # (spool, line layer, star drag, crank handle + knob are a separate rotating mesh: SM_Rod_ReelCrank)
    return b, [("Reel", (rx, 0.0, rz)), ("SegStart", (HANDLE_LEN, 0.0, 0.0))]


HANDLE_AXLE = (-1.6, 0.0, -1.9)      # crank axle position relative to the spool centre (the "Reel" socket); the crank mesh is attached with this offset


def build_spool():
    """Spool part of the baitcaster, centred on the spool axis (rotate around local Y): spool + line layer + dark spokes.
    It spins freely during the cast (line pays out) and with the handle (gear ratio) while reeling."""
    b = fa.Builder()
    cyl_y(b, 0.0, -1.6, 1.6, 0.0, 1.9, (0.88, 0.89, 0.92, 0.5))                                         # spool
    cyl_y(b, 0.0, -1.5, 1.5, 0.0, 1.78, (0.90, 0.92, 0.94))                                             # line layer
    for k in range(6):                                                                                  # dark spokes on the spool ends so the rotation is visible
        a = math.pi * k / 6.0
        for y in (-1.63, 1.63):
            swept_tube(b, [(math.cos(a) * 0.4, y, math.sin(a) * 0.4), (math.cos(a) * 1.75, y, math.sin(a) * 1.75)], 0.13, (0.10, 0.10, 0.12), n=5)
            swept_tube(b, [(-math.cos(a) * 0.4, y, -math.sin(a) * 0.4), (-math.cos(a) * 1.75, y, -math.sin(a) * 1.75)], 0.13, (0.10, 0.10, 0.12), n=5)
    return b, [("Axis", (0.0, 0.0, 0.0))]


def build_crank():
    """Handle part (gold star drag + crank arm + power knob), centred on the HANDLE AXLE (rotate around local Y).
    Attach it at the Reel socket with a relative offset of HANDLE_AXLE (-1.6, 0, -1.9) cm. Only turns when the player reels."""
    b = fa.Builder()
    star = []
    for k in range(20):
        a = 2 * math.pi * k / 20
        rad = 1.55 if k % 2 == 0 else 1.15
        star.append(((math.cos(a) * rad, 3.5, math.sin(a) * rad), GOLD))
    star_back = [((p[0], 3.0, p[2]), c) for (p, c) in star]
    b.loft([star_back, star])
    swept_tube(b, [(0.0, 3.1, 0.0), (0.0, 4.4, 0.0), (-3.4, 4.4, -3.9)], 0.42, STEEL, n=8)              # crank arm
    cyl_y(b, -3.4, 4.4, 6.9, -3.9, 0.85, (0.04, 0.04, 0.045))                                           # power knob
    return b, [("Axle", (0.0, 0.0, 0.0))]


def build_segment(i):
    b = fa.Builder()
    g0 = HANDLE_LEN + i * SEG_LEN
    axial_tube(b, 0.0, SEG_LEN, 5, lambda x: blank_radius(g0 + x), lambda x: (THREAD if (x < 1.2 and i > 0) else CARBON), n=12)
    # wire guide on top: ring (line passes through), two legs to the blank, thread wraps at the feet
    gx = SEG_LEN * 0.55
    rb = blank_radius(g0 + gx)
    ring_r = fa.lerp(1.45, 0.42, i / float(SEGMENTS - 1))
    top = rb + 0.35 + 2.0 * ring_r
    ring_pts = [(gx, math.sin(2 * math.pi * k / 18) * ring_r, rb + 0.35 + ring_r + math.cos(2 * math.pi * k / 18) * ring_r) for k in range(19)]
    swept_tube(b, ring_pts, 0.085, STEEL, n=5)
    for sx in (-0.5, 0.5):
        swept_tube(b, [(gx + sx * 1.6, 0.0, rb * 0.9), (gx + sx * 0.8, 0.0, rb + 0.4), (gx, 0.0, rb + 0.35 + ring_r * 0.15)], 0.075, STEEL, n=5)
        axial_tube(b, gx + sx * 1.6 - 0.35, gx + sx * 1.6 + 0.35, 1, lambda x: rb + 0.08, lambda x: THREAD, n=8)
    return b, [("End", (SEG_LEN, 0.0, 0.0))]


def main():
    mat = unreal.EditorAssetLibrary.load_asset("%s/%s" % (fa.OUT, fa.MAT_NAME))
    if mat is None:
        mat = fa.build_material()
    b, s = build_handle()
    fa.to_static_mesh(b, fa.OUT, "SM_Rod_Handle", mat, s)
    b, s = build_spool()
    fa.to_static_mesh(b, fa.OUT, "SM_Rod_ReelSpool", mat, s)
    b, s = build_crank()
    fa.to_static_mesh(b, fa.OUT, "SM_Rod_ReelCrank", mat, s)
    for i in range(SEGMENTS):
        b, s = build_segment(i)
        fa.to_static_mesh(b, fa.OUT, "SM_Rod_Seg_%d" % i, mat, s)
    # effect meshes (same as before)
    old = load("old_rod", BASE + "build_rod_effects.py") if False else None


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
