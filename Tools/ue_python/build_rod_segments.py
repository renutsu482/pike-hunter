# Pike Hunter - builds the BENDING rod parts and the catch-action effect meshes (step 7.2):
#   /Game/Fishing/Visuals/SM_Rod_Handle        cork grip + reel seat + reel (x = 0..45, +X forward), sockets "Reel", "SegStart" (x = 45)
#   /Game/Fishing/Visuals/SM_Rod_Seg_0 .. 7    eight blank pieces, each 24.4 cm long starting at its own origin (x = 0..24.4), tapering,
#                                              guide rings on every piece; sockets "End" (x = 24.4). Chain them in code and bend each a little.
#   /Game/Fishing/Visuals/SM_SplashRing        flat expanding ring for water splashes (scale it up while fading)
#   /Game/Fishing/Visuals/SM_Droplet           small water drop (stretched sphere)
#   /Game/Fishing/Visuals/SM_BiteMarker        floating "!" marker above the lure while a fish bites
# Uses the vertex color material of build_fishing_assets.py. Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import importlib.util
import math
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"
spec = importlib.util.spec_from_file_location("fa", BASE + "build_fishing_assets.py")
fa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(fa)

HANDLE_LEN = 45.0
ROD_LEN = 240.0
SEGMENTS = 8
SEG_LEN = (ROD_LEN - HANDLE_LEN) / SEGMENTS


def log(m):
    unreal.log("[rod_segments] " + str(m))


def blank_radius(x_global):
    # same taper as the single-piece rod: 1.15 cm at x = 30 down to 0.22 at the tip
    return fa.lerp(1.15, 0.22, fa.smooth((x_global - 30.0) / (ROD_LEN - 30.0)))


def build_handle():
    b = fa.Builder()
    fa.tube(b, lambda x: (x, 0.0, 0.0), 0.0, 30.0, 8, lambda x: 1.75 if x > 3 else 1.4, lambda x: fa.CORK)         # cork grip, slightly fatter than before
    fa.tube(b, lambda x: (x, 0.0, 0.0), 30.0, HANDLE_LEN, 4, lambda x: 2.0, lambda x: fa.METAL)                    # reel seat
    # reel: body + spool + handle arm + knob
    rx, rz = 38.0, -6.8
    rings = []
    for i in range(9):
        y = fa.lerp(-3.2, 3.2, i / 8.0)
        edge = abs(y) > 2.6
        rings.append([((rx + math.sin(2 * math.pi * k / 16) * 4.8, y, rz + math.cos(2 * math.pi * k / 16) * 4.8), (0.12, 0.12, 0.13) if edge else fa.METAL) for k in range(16)])
    b.loft(rings)
    fa.tube(b, lambda x: (x, 4.2, -3.0), 34.0, 41.0, 2, lambda x: 0.5, lambda x: (0.12, 0.12, 0.13), n=6)
    knob = []
    for i in range(5):
        y = 4.2 + 1.2 * i / 4.0
        knob.append([((36.5 + math.cos(2 * math.pi * k / 8) * 1.1, y, -9.5 + math.sin(2 * math.pi * k / 8) * 1.1), (0.05, 0.05, 0.05)) for k in range(8)])
    b.loft(knob)
    return b, [("Reel", (rx, 0.0, rz)), ("SegStart", (HANDLE_LEN, 0.0, 0.0))]


def build_segment(i):
    b = fa.Builder()
    g0 = HANDLE_LEN + i * SEG_LEN
    fa.tube(b, lambda x: (x, 0.0, 0.0), 0.0, SEG_LEN, 5,
            lambda x: blank_radius(g0 + x),
            lambda x: fa.RED_WRAP if (x < 1.6 and i > 0) else fa.CARBON)
    # guide ring standing on top of the blank, near the middle of the piece
    r = blank_radius(g0 + SEG_LEN * 0.5) + 0.9
    rings = []
    for j in range(3):
        xx = SEG_LEN * 0.5 + (j - 1) * 0.5
        rings.append([((xx, math.sin(2 * math.pi * k / 8) * 1.3, r + 0.8 + math.cos(2 * math.pi * k / 8) * 1.3), fa.METAL) for k in range(8)])
    b.loft(rings)
    return b, [("End", (SEG_LEN, 0.0, 0.0))]


def build_splash_ring():
    b = fa.Builder()
    WHITE = (0.92, 0.96, 1.0)
    rings = []
    for k in range(2):        # a thin flat torus: outer radius 10 cm, tube 0.8 cm
        pass
    n_major, n_minor = 24, 6
    R, r = 10.0, 0.9
    ring_list = []
    for i in range(n_major):
        a = 2 * math.pi * i / n_major
        ring = []
        for j in range(n_minor):
            t = 2 * math.pi * j / n_minor
            rr = R + r * math.cos(t)
            ring.append(((math.cos(a) * rr, math.sin(a) * rr, r * 0.5 * math.sin(t)), WHITE))
        ring_list.append(ring)
    ring_list.append(ring_list[0])
    b.loft(ring_list, close_start=False, close_end=False)
    return b, []


def build_droplet():
    b = fa.Builder()
    rings = []
    for i in range(8):
        t = i / 7.0
        z = fa.lerp(-1.6, 2.2, t)
        r = 1.0 * math.sin(math.pi * (0.08 + 0.84 * t)) ** 0.8
        rings.append([((math.cos(2 * math.pi * k / 8) * r, math.sin(2 * math.pi * k / 8) * r, z), (0.85, 0.93, 1.0)) for k in range(8)])
    b.loft(rings)
    return b, []


def build_bite_marker():
    """A flat "!" made of a tapered bar and a dot, facing +X (billboard it in code)."""
    b = fa.Builder()
    RED = (0.95, 0.12, 0.08)
    def quad(x, y0, y1, w0, w1):
        a = b.v((x, -w0, y0), RED); bb = b.v((x, w0, y0), RED); c = b.v((x, w1, y1), RED); d = b.v((x, -w1, y1), RED)
        b.quad(a, bb, c, d)
    quad(0.0, 3.0, 13.0, 1.2, 2.2)        # bar
    quad(0.0, 0.0, 2.0, 1.1, 1.1)         # dot
    return b, []


def main():
    mat = unreal.EditorAssetLibrary.load_asset("%s/%s" % (fa.OUT, fa.MAT_NAME))
    if mat is None:
        mat = fa.build_material()
    b, s = build_handle()
    fa.to_static_mesh(b, fa.OUT, "SM_Rod_Handle", mat, s)
    for i in range(SEGMENTS):
        b, s = build_segment(i)
        fa.to_static_mesh(b, fa.OUT, "SM_Rod_Seg_%d" % i, mat, s)
    for name, fn in (("SM_SplashRing", build_splash_ring), ("SM_Droplet", build_droplet), ("SM_BiteMarker", build_bite_marker)):
        b, s = fn()
        fa.to_static_mesh(b, fa.OUT, name, mat, s)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
