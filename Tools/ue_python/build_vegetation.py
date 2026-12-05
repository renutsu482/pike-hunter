# Pike Hunter - ground cover realism pass: procedural grass tufts, wildflowers and shoreline reeds/cattails with wind sway,
# scattered with the engine foliage system (InstancedFoliageActor, hierarchical instancing) in the 3 lake levels and the menu level.
#   Meshes  /Game/Lake/Vegetation/SM_Veg_Grass_A/B, SM_Veg_Reed, SM_Veg_Flower_White/Yellow/Violet  (vertex colour = blade colour, vertex alpha = sway weight)
#   Material /Game/Lake/Vegetation/M_Veg_Wind (+ MI_Veg_Grass / MI_Veg_Reed / MI_Veg_Flower with different sway amplitude), two sided, world position offset wind
# Idempotent: old SM_Veg_* instances are cleared before scattering again. Never touches the spruce / rock foliage.
# Env PIKE_LAKE = lake_01 | lake_02 | lake_03 | menu (default: all), PIKE_VEG_DENSITY (default 1.0) scales the amount.
# Run with Tools\run_ue_python.ps1 (editor closed).
import importlib.util
import math
import os
import random
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"
OUT = "/Game/Lake/Vegetation"
LEVELS = {
    "lake_01": "/Game/Lake/Lvl_Lake01",
    "lake_02": "/Game/Lake/Lvl_Lake02",
    "lake_03": "/Game/Lake/Lvl_Lake03",
    "menu": "/Game/Menu/Lvl_MainMenu",
}
DENSITY = float(os.environ.get("PIKE_VEG_DENSITY", "1.0"))
lib = unreal.MaterialEditingLibrary


def log(m):
    unreal.log("[vegetation] " + str(m))


def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


fa = load_module("fa", BASE + "build_fishing_assets.py")      # Builder + to_static_mesh


def terrain_for(key):
    mod = load_module("terrain_" + key, BASE + "build_lake_assets.py")
    if key not in ("lake_01", "menu"):
        cfg = load_module("lake_configs_" + key, BASE + "lake_configs.py").VARIANTS[key]
        mod.HALF_SIZE = cfg["half_size"]
        mod.CELLS = cfg["cells"]
        mod.LAKE_CENTER = cfg["center"]
        mod.LAKE_RADII = cfg["radii"]
        mod.LAKE_DEPTH = cfg["depth"]
        mod.HILL_HEIGHT = cfg["hills"]
    return mod


# ------------------------------------------------------------------ material
def scalar_param(mat, name, default, x, y):
    n = lib.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property("parameter_name", name)
    n.set_editor_property("default_value", float(default))
    return n


def build_material():
    path = OUT + "/M_Veg_Wind"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_Veg_Wind", OUT, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)   # foliage instances need this, otherwise the default material is used in game

    def node(cls, x=0, y=0):
        return lib.create_material_expression(mat, cls, x, y)

    def link(a, b, pin, src_pin=""):
        if not lib.connect_material_expressions(a, src_pin, b, pin):
            log("LINK FAILED %s -> %s.%s" % (a.get_class().get_name(), b.get_class().get_name(), pin))

    def const(v, x=0, y=0):
        n = node(unreal.MaterialExpressionConstant, x, y)
        n.set_editor_property("r", float(v))
        return n

    def bin_(cls, a, b, x=0, y=0):
        n = node(cls, x, y)
        link(a, n, "A")
        link(b, n, "B")
        return n

    def mask(a, r, g, b, x=0, y=0):
        n = node(unreal.MaterialExpressionComponentMask, x, y)
        for ch, v in (("r", r), ("g", g), ("b", b), ("a", False)):
            n.set_editor_property(ch, v)
        link(a, n, "")
        return n

    # base colour: vertex colour * per-instance brightness/hue variation
    vc = node(unreal.MaterialExpressionVertexColor, -1200, 0)
    rnd = node(unreal.MaterialExpressionPerInstanceRandom, -1200, 200)
    tint_a = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -1000, 300)
    tint_a.set_editor_property("constant", unreal.LinearColor(0.82, 0.90, 0.78, 1.0))
    tint_b = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -1000, 380)
    tint_b.set_editor_property("constant", unreal.LinearColor(1.15, 1.08, 0.82, 1.0))
    tint = node(unreal.MaterialExpressionLinearInterpolate, -800, 300)
    link(tint_a, tint, "A")
    link(tint_b, tint, "B")
    link(rnd, tint, "Alpha")
    rgb = mask(vc, True, True, True, -1000, 0)
    base = bin_(unreal.MaterialExpressionMultiply, rgb, tint, -600, 100)
    base = bin_(unreal.MaterialExpressionMultiply, base, const(2.4, -500, 160), -400, 100)       # vertex colours are authored dark; lift so blades match the ground texture
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(bin_(unreal.MaterialExpressionMultiply, base, const(0.10, -400, 220), -250, 200), "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)   # keeps shaded blades from going black
    lib.connect_material_property(const(0.78, -600, 260), "", unreal.MaterialProperty.MP_ROUGHNESS)

    # wind: two travelling sine waves over world position, weighted by vertex alpha (0 at the root, 1 at the tip) squared, scaled by "WindAmp" (cm)
    wp = node(unreal.MaterialExpressionWorldPosition, -1400, 700)
    wx = mask(wp, True, False, False, -1200, 700)
    wy = mask(wp, False, True, False, -1200, 800)
    time = node(unreal.MaterialExpressionTime, -1400, 900)
    # phase = time*1.7 + x*0.0043 + y*0.0031 + random*6.283
    t1 = bin_(unreal.MaterialExpressionMultiply, time, const(1.7), -1000, 900)
    px = bin_(unreal.MaterialExpressionMultiply, wx, const(0.0043), -1000, 700)
    py = bin_(unreal.MaterialExpressionMultiply, wy, const(0.0031), -1000, 800)
    pr = bin_(unreal.MaterialExpressionMultiply, rnd, const(6.283), -1000, 1000)
    ph = bin_(unreal.MaterialExpressionAdd, bin_(unreal.MaterialExpressionAdd, t1, px, -800, 800), bin_(unreal.MaterialExpressionAdd, py, pr, -800, 950), -600, 850)
    s1 = node(unreal.MaterialExpressionSine, -400, 850)
    link(ph, s1, "")
    # slower gust: time*0.43 + x*0.0012
    t2 = bin_(unreal.MaterialExpressionMultiply, time, const(0.43), -1000, 1100)
    p2 = bin_(unreal.MaterialExpressionAdd, t2, bin_(unreal.MaterialExpressionMultiply, wx, const(0.0012), -1000, 1200), -800, 1150)
    s2 = node(unreal.MaterialExpressionSine, -400, 1150)
    link(p2, s2, "")
    gust = bin_(unreal.MaterialExpressionAdd, s1, bin_(unreal.MaterialExpressionMultiply, s2, const(0.8), -300, 1150), -200, 1000)
    alpha = node(unreal.MaterialExpressionVertexColor, -600, 1300)
    weight = node(unreal.MaterialExpressionMultiply, -200, 1300)       # alpha^2 (the vertex colour node has an "A" output pin)
    link(alpha, weight, "A", "A")
    link(alpha, weight, "B", "A")
    amp = scalar_param(mat, "WindAmp", 4.0, -400, 1450)
    mag = bin_(unreal.MaterialExpressionMultiply, bin_(unreal.MaterialExpressionMultiply, gust, weight, 0, 1100), amp, 200, 1200)
    # wind direction (1, 0.45, 0), small vertical droop so tips do not stretch
    dirv = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, 0, 1400)
    dirv.set_editor_property("constant", unreal.LinearColor(1.0, 0.45, -0.08, 1.0))
    offs = bin_(unreal.MaterialExpressionMultiply, mag, dirv, 400, 1200)
    lib.connect_material_property(offs, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("material " + path)
    return mat


def build_instance(mat, name, amp):
    path = OUT + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mi = tools.create_asset(name, OUT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", mat)
    pi = unreal.MaterialParameterInfo()
    pi.set_editor_property("name", "WindAmp")
    e = unreal.ScalarParameterValue()
    e.set_editor_property("parameter_info", pi)
    e.set_editor_property("parameter_value", float(amp))
    mi.set_editor_property("scalar_parameter_values", [e])
    unreal.MaterialEditingLibrary.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_asset(path)
    return mi


# ------------------------------------------------------------------ meshes
def lerp3(a, b, t):
    return (a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t)


def blade(b, rng, x, y, height, width, ang, lean, c0, c1, segs=3, base_weight=0.0):
    """One tapered, curved blade (triangle strip). Vertex alpha = sway weight (0 at the root, 1 at the tip)."""
    dx, dy = math.cos(ang), math.sin(ang)
    px, py = -dy, dx                                   # horizontal perpendicular
    rows = []
    for s in range(segs + 1):
        t = s / float(segs)
        z = height * t
        off = lean * height * t * t
        cx, cy = x + dx * off, y + dy * off
        hw = 0.5 * width * (1.0 - 0.9 * t) if s < segs else 0.0
        col = lerp3(c0, c1, t ** 0.8)
        a = base_weight + (1.0 - base_weight) * t
        if s < segs:
            rows.append((b.v((cx - px * hw, cy - py * hw, z), col + (a,)), b.v((cx + px * hw, cy + py * hw, z), col + (a,))))
        else:
            rows.append((b.v((cx, cy, z), col + (a,)), None))
    for s in range(segs):
        l0, r0 = rows[s]
        l1, r1 = rows[s + 1]
        if r1 is None:
            b.tri(l0, r0, l1)
        else:
            b.quad(l0, r0, r1, l1)


def tuft(seed, blades, hmin, hmax, radius, wmin, wmax, dry=0.12):
    rng = random.Random(seed)
    b = fa.Builder()
    for i in range(blades):
        r = radius * math.sqrt(rng.random())
        a = rng.uniform(0.0, 2.0 * math.pi)
        h = rng.uniform(hmin, hmax)
        g = rng.uniform(0.85, 1.15)
        c0 = (0.05 * g, 0.085 * g, 0.025)
        if rng.random() < dry:
            c1 = (0.34 * g, 0.31 * g, 0.12)          # sun dried blade
        else:
            c1 = (0.20 * g, 0.34 * g, 0.075 + 0.04 * rng.random())
        blade(b, rng, r * math.cos(a), r * math.sin(a), h, rng.uniform(wmin, wmax), a + rng.uniform(-0.7, 0.7), rng.uniform(0.1, 0.42), c0, c1)
    return b


def reed_clump(seed):
    rng = random.Random(seed)
    b = fa.Builder()
    for i in range(11):
        r = 9.0 * math.sqrt(rng.random())
        a = rng.uniform(0.0, 2.0 * math.pi)
        h = rng.uniform(120.0, 200.0)
        ang = a + rng.uniform(-0.5, 0.5)
        lean = rng.uniform(0.04, 0.22)
        c0 = (0.06, 0.11, 0.03)
        c1 = (0.17, 0.27, 0.10) if rng.random() > 0.2 else (0.27, 0.21, 0.10)    # a few browned tips (less lime, more natural green)
        blade(b, rng, r * math.cos(a), r * math.sin(a), h, rng.uniform(1.6, 2.6), ang, lean, c0, c1, segs=4)
    # cattails: thin stem + brown head
    for i in range(3):
        r = 7.0 * math.sqrt(rng.random())
        a = rng.uniform(0.0, 2.0 * math.pi)
        x, y = r * math.cos(a), r * math.sin(a)
        h = rng.uniform(150.0, 190.0)
        blade(b, rng, x, y, h, 0.9, a, 0.05, (0.07, 0.12, 0.04), (0.18, 0.2, 0.06), segs=4)
        rings = []
        for k in range(5):
            t = k / 4.0
            z = h * 0.86 + t * 13.0
            rad = 1.15 * math.sin(math.pi * (0.1 + 0.8 * t)) + 0.15
            ring = [((x + 0.05 * h * 0.86 ** 2 * math.cos(a) + rad * math.cos(2 * math.pi * q / 6),
                      y + 0.05 * h * 0.86 ** 2 * math.sin(a) + rad * math.sin(2 * math.pi * q / 6), z), (0.17, 0.09, 0.04, 1.0)) for q in range(6)]
            rings.append(ring)
        b.loft(rings)
    return b


def flower(seed, petal, centre):
    rng = random.Random(seed)
    b = fa.Builder()
    h = rng.uniform(22.0, 34.0)
    ang = rng.uniform(0.0, 6.28)
    blade(b, rng, 0.0, 0.0, h, 0.7, ang, 0.18, (0.05, 0.09, 0.025), (0.12, 0.2, 0.05), segs=3)
    dx, dy = math.cos(ang), math.sin(ang)
    off = 0.18 * h
    cx, cy, cz = dx * off, dy * off, h
    c = b.v((cx, cy, cz + 0.4), centre + (1.0,))
    ring = [b.v((cx + 2.3 * math.cos(2 * math.pi * k / 8), cy + 2.3 * math.sin(2 * math.pi * k / 8), cz + (0.0 if k % 2 else 0.5)), petal + (1.0,)) for k in range(8)]
    for k in range(8):
        b.tri(c, ring[k], ring[(k + 1) % 8])
    return b


def build_static_material():
    """Plain vertex-colour PBR material for pebbles and driftwood (no wind). Needs the instanced-meshes usage flag for foliage."""
    path = OUT + "/M_Veg_Static"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset("M_Veg_Static", OUT, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    vc = lib.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -600, 0)
    k = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -600, 200)
    k.set_editor_property("r", 0.88)
    rough = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 200)
    rough.set_editor_property("r", 0.9)
    mul = lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 0)
    lib.connect_material_expressions(vc, "", mul, "A")
    lib.connect_material_expressions(k, "", mul, "B")
    lib.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    return mat


def pebble(seed, size):
    """Rounded, flattened lumpy stone: latitude rings with low-frequency radius noise, grey/brown speckled vertex colours."""
    rng = random.Random(seed)
    b = fa.Builder()
    base = rng.choice(((0.30, 0.29, 0.27), (0.36, 0.33, 0.28), (0.24, 0.24, 0.25), (0.42, 0.38, 0.31)))
    lumps = [(rng.uniform(0, 6.28), rng.uniform(0.8, 2.2), rng.uniform(0.08, 0.2)) for _ in range(3)]
    rings = []
    for i in range(1, 8):
        phi = math.pi * i / 8.0
        ring = []
        for k in range(12):
            th = 2.0 * math.pi * k / 12
            r = size * (1.0 + sum(a * math.sin(f * th + p + phi) for p, f, a in lumps))
            shade = 0.85 + 0.3 * rng.random()
            ring.append(((r * math.sin(phi) * math.cos(th), r * math.sin(phi) * math.sin(th) * 0.8, r * 0.45 * math.cos(phi) + size * 0.25), tuple(c * shade for c in base)))
        rings.append(ring)
    b.loft(rings)
    return b


def driftwood(seed, length, radius):
    """Weathered log lying on the ground: slightly bent, knobbly bark, pale cut ends."""
    rng = random.Random(seed)
    b = fa.Builder()
    bark = (0.20, 0.15, 0.10)
    pale = (0.42, 0.36, 0.28)
    n = 10
    bend = rng.uniform(-0.12, 0.12) * length
    rings = []
    for i in range(n + 1):
        t = i / float(n)
        x = (t - 0.5) * length
        r = radius * (1.0 - 0.25 * t) * (1.0 + 0.10 * math.sin(t * 14.0 + seed))
        cy = bend * math.sin(t * math.pi)
        col = pale if i in (0, n) else tuple(c * (0.8 + 0.4 * rng.random()) for c in bark)
        ring = []
        for k in range(10):
            a = 2.0 * math.pi * k / 10
            rr = r * (1.0 + 0.12 * math.sin(a * 3 + t * 9.0 + seed) + 0.05 * rng.random())
            ring.append(((x, cy + math.cos(a) * rr, radius + math.sin(a) * rr * 0.9), col))
        rings.append(ring)
    b.loft(rings)
    # a couple of broken branch stubs
    for _ in range(2):
        t = rng.uniform(0.2, 0.7)
        x = (t - 0.5) * length
        a = rng.uniform(0.3, 1.2) * rng.choice((-1, 1))
        swept = [(x, bend * math.sin(t * math.pi), radius * 1.3), (x + 4.0, bend * math.sin(t * math.pi) + math.sin(a) * radius * 1.6, radius * 1.3 + math.cos(a) * radius * 1.8)]
        lures_mod = load_module("lures_v", BASE + "build_lures.py")
        lures_mod.swept_tube(b, swept, radius * 0.28, bark, n=6, taper_end=True)
    return b


def build_meshes(mat):
    made = {}
    static_mat = build_static_material()
    for name, builder in (("SM_Veg_Pebble_A", pebble(1, 5.0)), ("SM_Veg_Pebble_B", pebble(2, 8.0)), ("SM_Veg_Pebble_C", pebble(3, 3.2)),
                          ("SM_Veg_Log_A", driftwood(1, 210.0, 7.5)), ("SM_Veg_Log_B", driftwood(2, 130.0, 5.0))):
        fa.to_static_mesh(builder, OUT, name, static_mat)
        made[name] = unreal.EditorAssetLibrary.load_asset(OUT + "/" + name)
    specs = {
        "SM_Veg_Grass_A": tuft(11, 26, 24.0, 46.0, 13.0, 2.2, 3.6),
        "SM_Veg_Grass_B": tuft(23, 32, 45.0, 92.0, 17.0, 2.6, 4.2, dry=0.2),
        "SM_Veg_Reed": reed_clump(5),
        "SM_Veg_Flower_White": flower(3, (0.85, 0.85, 0.78), (0.9, 0.7, 0.1)),
        "SM_Veg_Flower_Yellow": flower(4, (0.95, 0.72, 0.08), (0.5, 0.3, 0.05)),
        "SM_Veg_Flower_Violet": flower(6, (0.42, 0.26, 0.68), (0.9, 0.8, 0.3)),
    }
    for name, builder in specs.items():
        fa.to_static_mesh(builder, OUT, name, mat)
        made[name] = unreal.EditorAssetLibrary.load_asset(OUT + "/" + name)
    return made


# ------------------------------------------------------------------ scattering
def hash01(ix, iy, seed):
    h = (ix * 374761393 + iy * 668265263 + seed * 2147483647) & 0xFFFFFFFF
    h = (h ^ (h >> 13)) * 1274126177 & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def vnoise(x, y, cell, seed):
    """Smooth value noise in 0..1, feature size = cell (cm)."""
    fx, fy = x / cell, y / cell
    ix, iy = math.floor(fx), math.floor(fy)
    tx, ty = fx - ix, fy - iy
    tx, ty = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)
    a, b = hash01(ix, iy, seed), hash01(ix + 1, iy, seed)
    c, d = hash01(ix, iy + 1, seed), hash01(ix + 1, iy + 1, seed)
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


def foliage_type(mesh, cull_end):
    name = "FT_" + mesh.get_name()
    path = "/Game/Lake/Vegetation/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        ft = unreal.EditorAssetLibrary.load_asset(path)
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        ft = tools.create_asset(name, "/Game/Lake/Vegetation", unreal.FoliageType_InstancedStaticMesh, unreal.FoliageType_InstancedStaticMeshFactory())
    ft.set_editor_property("mesh", mesh)
    ft.set_editor_property("collision_with_world", False)
    ft.set_editor_property("cast_shadow", False)
    ft.set_editor_property("cast_dynamic_shadow", False)
    for prop, val in (("cull_distance", unreal.Int32Interval(0, int(cull_end))),):
        try:
            ft.set_editor_property(prop, val)
        except Exception as e:
            log("could not set %s on %s: %s" % (prop, name, e))
    unreal.EditorAssetLibrary.save_asset(path)
    return ft


def clear_old(eas):
    cleared = 0
    for act in eas.get_all_level_actors():
        if act.get_class().get_name() != "InstancedFoliageActor":
            continue
        for comp in act.get_components_by_class(unreal.InstancedStaticMeshComponent):
            sm = comp.get_editor_property("static_mesh")
            if sm is not None and sm.get_name().startswith("SM_Veg_"):
                try:
                    comp.clear_instances()
                    cleared += 1
                except Exception as e:
                    log("clear_instances FAILED on %s: %s" % (sm.get_name(), e))
    return cleared


def scatter(key, meshes):
    terrain = terrain_for(key)
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not lvl_sub.load_level(LEVELS[key]):
        raise RuntimeError("could not load " + LEVELS[key])
    log("%s: cleared %d old vegetation components" % (key, clear_old(eas)))
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    wz = terrain.WATER_Z
    cx, cy = terrain.LAKE_CENTER
    rx, ry = terrain.LAKE_RADII
    docks = [a.get_actor_location() for a in eas.get_all_level_actors() if a.get_actor_label().startswith("DockPier_")]
    rng = random.Random(hash(key) & 0xFFFF)
    batches = {}

    def add(mesh_name, x, y, z, scale, yaw, cull_end):
        ft = foliage_type(meshes[mesh_name], cull_end)
        batches.setdefault(ft, []).append(unreal.Transform(unreal.Vector(x, y, z), unreal.Rotator(0.0, 0.0, yaw), unreal.Vector(scale, scale, scale * rng.uniform(0.9, 1.15))))

    def near_dock(x, y, rad):
        return any(math.hypot(x - d.x, y - d.y) < rad for d in docks)

    # candidate grid over the lake surroundings
    span_x, span_y = rx * 1.95, ry * 1.95
    ring_area = math.pi * rx * ry * (1.9 ** 2 - 1.0)      # only the ring r = 1.0..1.9 around the lake gets ground cover
    spacing = max(95.0, math.sqrt(ring_area / (22000.0 * DENSITY)))
    counts = {"grass": 0, "flower": 0, "reed": 0}
    gx = cx - span_x
    while gx <= cx + span_x:
        gy = cy - span_y
        while gy <= cy + span_y:
            x = gx + rng.uniform(-0.5, 0.5) * spacing
            y = gy + rng.uniform(-0.5, 0.5) * spacing
            gy += spacing
            r = terrain.lake_r(x, y)
            if r < 1.0 or r > 1.9:
                continue
            z = terrain.height_and_color(x, y)[0]
            if z < wz + 45.0 or z > 420.0:
                continue
            if near_dock(x, y, 260.0):
                continue
            clump = vnoise(x, y, 900.0, 3)                   # big patches: meadow vs sparse
            fade = 1.0 - terrain.smoothstep(1.35, 1.9, r)    # thins out away from the shore
            ramp = terrain.smoothstep(wz + 45.0, wz + 100.0, z)
            p = (0.30 + 0.70 * clump) * (0.35 + 0.65 * fade) * ramp
            if rng.random() < p:
                tall = vnoise(x, y, 450.0, 9) > 0.62
                name = "SM_Veg_Grass_B" if tall else "SM_Veg_Grass_A"
                add(name, x, y, z - 1.0, rng.uniform(0.75, 1.3), rng.uniform(0.0, 360.0), 6500)
                counts["grass"] += 1
            if vnoise(x, y, 700.0, 21) > 0.68 and rng.random() < 0.30 * ramp:
                col = rng.choices(["SM_Veg_Flower_White", "SM_Veg_Flower_Yellow", "SM_Veg_Flower_Violet"], weights=[0.4, 0.4, 0.2])[0]
                for _ in range(rng.randint(1, 3)):
                    fx, fy = x + rng.uniform(-35, 35), y + rng.uniform(-35, 35)
                    fz = terrain.height_and_color(fx, fy)[0]
                    if fz > wz + 60.0:
                        add(col, fx, fy, fz - 1.0, rng.uniform(0.8, 1.25), rng.uniform(0.0, 360.0), 4000)
                        counts["flower"] += 1
        gx += spacing

    # dense meadow around the player start (where the player stands and looks at the ground), spacing 70 cm within 45 m
    start = None
    for a in eas.get_all_level_actors():
        if a.get_class().get_name() == "PlayerStart":
            start = a.get_actor_location()
            break
    if start is not None:
        S, R = 70.0, 4500.0 * min(1.0, DENSITY + 0.3)
        gx = start.x - R
        while gx <= start.x + R:
            gy = start.y - R
            while gy <= start.y + R:
                x = gx + rng.uniform(-0.5, 0.5) * S
                y = gy + rng.uniform(-0.5, 0.5) * S
                gy += S
                d = math.hypot(x - start.x, y - start.y)
                if d > R or d < 70.0:
                    continue
                z = terrain.height_and_color(x, y)[0]
                if z < wz + 45.0 or z > 420.0 or near_dock(x, y, 200.0):
                    continue
                ramp = terrain.smoothstep(wz + 45.0, wz + 100.0, z)
                clump = vnoise(x, y, 700.0, 4)
                if rng.random() < (0.45 + 0.4 * clump) * ramp * (1.0 - 0.5 * terrain.smoothstep(R * 0.6, R, d)):
                    tall = vnoise(x, y, 380.0, 12) > 0.66
                    add("SM_Veg_Grass_B" if tall else "SM_Veg_Grass_A", x, y, z - 1.0, rng.uniform(0.8, 1.35), rng.uniform(0.0, 360.0), 6500)
                    counts["grass"] += 1
            gx += S
        log("%s: dense meadow around player start %s" % (key, start))

    # reeds and cattails: clumps along the waterline, in the shallows, with gaps (and none next to the docks)
    n = 720
    for k in range(n):
        a = 2.0 * math.pi * k / n
        if vnoise(a * 4000.0, 77.0, 1300.0, 5) < 0.42:
            continue
        dx, dy = math.cos(a), math.sin(a)
        lo, hi = 0.0, max(rx, ry) * 2.2
        for _ in range(36):
            mid = 0.5 * (lo + hi)
            if terrain.height_and_color(cx + dx * mid, cy + dy * mid)[0] < wz:
                lo = mid
            else:
                hi = mid
        d = 0.5 * (lo + hi)
        sx, sy = cx + dx * d, cy + dy * d
        if near_dock(sx, sy, 2200.0):
            continue
        if rng.random() > 0.55 * DENSITY:
            continue
        for _ in range(rng.randint(1, 3)):
            back = rng.uniform(-30.0, 110.0)                 # into the water (negative = onto the bank)
            x, y = sx - dx * back + rng.uniform(-30, 30), sy - dy * back + rng.uniform(-30, 30)
            z = terrain.height_and_color(x, y)[0]
            if wz - 55.0 < z < wz + 40.0:
                add("SM_Veg_Reed", x, y, z - 6.0, rng.uniform(0.8, 1.35), rng.uniform(0.0, 360.0), 9000)
                counts["reed"] += 1

    # shoreline detail: pebble clusters on the wet band and the odd piece of driftwood on the bank
    def shore_point(a):
        dx, dy = math.cos(a), math.sin(a)
        lo, hi = 0.0, max(rx, ry) * 2.2
        for _ in range(36):
            mid = 0.5 * (lo + hi)
            if terrain.height_and_color(cx + dx * mid, cy + dy * mid)[0] < wz:
                lo = mid
            else:
                hi = mid
        d = 0.5 * (lo + hi)
        return cx + dx * d, cy + dy * d, dx, dy

    counts["pebble"] = 0
    counts["log"] = 0
    n = 900
    for k in range(n):
        a = 2.0 * math.pi * k / n
        if vnoise(a * 3000.0, 31.0, 900.0, 8) < 0.35 or rng.random() > 0.5 * DENSITY:
            continue
        sx, sy, dx, dy = shore_point(a)
        for _ in range(rng.randint(5, 14)):
            back = rng.gauss(10.0, 45.0)                      # + = up the bank
            x, y = sx + dx * back + rng.gauss(0, 35), sy + dy * back + rng.gauss(0, 35)
            z = terrain.height_and_color(x, y)[0]
            if wz - 30.0 < z < wz + 55.0 and not near_dock(x, y, 180.0):
                add(rng.choice(("SM_Veg_Pebble_A", "SM_Veg_Pebble_A", "SM_Veg_Pebble_B", "SM_Veg_Pebble_C", "SM_Veg_Pebble_C")), x, y, z - 1.5, rng.uniform(0.6, 1.5), rng.uniform(0.0, 360.0), 5000)
                counts["pebble"] += 1
    for _ in range(14):
        a = rng.uniform(0.0, 2.0 * math.pi)
        sx, sy, dx, dy = shore_point(a)
        back = rng.uniform(60.0, 220.0)
        x, y = sx + dx * back, sy + dy * back
        z = terrain.height_and_color(x, y)[0]
        if wz + 8.0 < z < wz + 110.0 and not near_dock(x, y, 900.0):
            add(rng.choice(("SM_Veg_Log_A", "SM_Veg_Log_B")), x, y, z - 3.0, rng.uniform(0.8, 1.25), math.degrees(a) + 90.0 + rng.uniform(-40, 40), 9000)
            counts["log"] += 1
    log("%s: pebbles %d, logs %d" % (key, counts["pebble"], counts["log"]))

    for ft, transforms in batches.items():
        unreal.InstancedFoliageActor.add_instances(world, ft, transforms)
    log("%s: spacing %.0f, grass %d, flowers %d, reed clumps %d, docks avoided %d" % (key, spacing, counts["grass"], counts["flower"], counts["reed"], len(docks)))
    lvl_sub.save_current_level()
    log("%s: saved" % key)


def main():
    for d in (OUT,):
        if not unreal.EditorAssetLibrary.does_directory_exist(d):
            unreal.EditorAssetLibrary.make_directory(d)
    mat = build_material()
    build_instance(mat, "MI_Veg_Grass", 4.0)
    reed_mi = build_instance(mat, "MI_Veg_Reed", 13.0)
    flower_mi = build_instance(mat, "MI_Veg_Flower", 3.5)
    grass_mi = unreal.EditorAssetLibrary.load_asset(OUT + "/MI_Veg_Grass")
    meshes = build_meshes(grass_mi)
    for name, mi in (("SM_Veg_Reed", reed_mi), ("SM_Veg_Flower_White", flower_mi), ("SM_Veg_Flower_Yellow", flower_mi), ("SM_Veg_Flower_Violet", flower_mi)):
        meshes[name].set_material(0, mi)
        unreal.EditorAssetLibrary.save_asset(OUT + "/" + name)
    only = os.environ.get("PIKE_LAKE", "")
    for key in ([only] if only else list(LEVELS.keys())):
        try:
            scatter(key, meshes)
        except Exception as e:
            import traceback
            log("FAILED %s: %s\n%s" % (key, e, traceback.format_exc()))


main()
