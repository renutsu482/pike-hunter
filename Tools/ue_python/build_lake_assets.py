# Pike Hunter - builds the lake terrain static mesh and the two simple materials (terrain + single layer water).
# Idempotent: existing assets with the same name are deleted and rebuilt. Run with Tools\run_ue_python.ps1 (editor closed).
import math
import unreal

LAKE_DIR = "/Game/Lake"

# ---- Terrain parameters (cm). Everything tunable lives here, nothing is hidden in the code below. ----
HALF_SIZE = 20000.0          # terrain is 400 m x 400 m
CELLS = 400                  # 400 x 400 cells -> 100 cm per cell, ~161k vertices (smooth shoreline where it meets the water)
LAKE_CENTER = (0.0, 9000.0)
LAKE_RADII = (7000.0, 5500.0)  # ellipse radii (x, y)
LAKE_DEPTH = 450.0           # deepest point below the shore line
SHORE_Z = 0.0
WATER_Z = -10.0
HILL_HEIGHT = 900.0


def log(msg):
    unreal.log("[lake_assets] " + str(msg))


def smoothstep(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3.0 - 2.0 * t)


def noise(x, y):
    # cheap deterministic smooth noise in [-1, 1]
    return (math.sin(x * 0.00031 + 1.3) * math.sin(y * 0.00027 + 0.4) * 0.5
            + math.sin(x * 0.00083 + y * 0.00061 + 2.1) * 0.3
            + math.sin(x * 0.0021 - y * 0.0017 + 0.7) * 0.2)


def lake_r(x, y):
    """Normalized distance from the lake center: < 1 is water, 1 is the shore line, grows outward."""
    cx, cy = LAKE_CENTER
    ax, by = LAKE_RADII
    dx, dy = (x - cx) / ax, (y - cy) / by
    ang = math.atan2(dy, dx)
    r = math.sqrt(dx * dx + dy * dy)
    # irregular shoreline
    return r * (1.0 + 0.10 * math.sin(3.0 * ang + 0.5) + 0.06 * math.sin(7.0 * ang + 2.0) + 0.04 * noise(x, y))


def height_and_color(x, y):
    r = lake_r(x, y)
    if r < 1.0:
        z = SHORE_Z - LAKE_DEPTH * (1.0 - r * r)
    else:
        rise = 160.0 * (1.0 - math.exp(-(r - 1.0) * 2.5))
        hills = HILL_HEIGHT * smoothstep(1.4, 3.2, r) * (0.55 + 0.45 * noise(x * 1.7, y * 1.7))
        z = SHORE_Z + rise + hills + 40.0 * noise(x * 3.1, y * 3.1) * smoothstep(1.0, 1.6, r)
    # vertex color (linear): lake bed, sand strip near the water line, grass, darker forest floor on the hills
    bed = (0.10, 0.085, 0.06)
    sand = (0.42, 0.36, 0.25)
    grass = (0.09, 0.15, 0.05)
    forest = (0.06, 0.09, 0.04)
    if z < WATER_Z:
        t = smoothstep(WATER_Z - 250.0, WATER_Z, z)
        col = tuple(bed[i] * (1 - t) + sand[i] * t for i in range(3))
    else:
        t_sand = 1.0 - smoothstep(WATER_Z, WATER_Z + 70.0, z)
        t_forest = smoothstep(250.0, 700.0, z)
        base = tuple(grass[i] * (1 - t_forest) + forest[i] * t_forest for i in range(3))
        col = tuple(base[i] * (1 - t_sand) + sand[i] * t_sand for i in range(3))
    return z, col


def delete_if_exists(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)


def build_terrain():
    n = CELLS + 1
    step = (2.0 * HALF_SIZE) / CELLS
    positions, colors = [], []
    for j in range(n):
        for i in range(n):
            x = -HALF_SIZE + i * step
            y = -HALF_SIZE + j * step
            z, c = height_and_color(x, y)
            positions.append(unreal.Vector(x, y, z))
            colors.append(unreal.LinearColor(c[0], c[1], c[2], 1.0))
    tris = []
    for j in range(CELLS):
        for i in range(CELLS):
            a = j * n + i
            b = a + 1
            c = a + n
            d = c + 1
            tris.append(unreal.IntVector(a, c, b))
            tris.append(unreal.IntVector(b, c, d))
    log("grid %dx%d, %d vertices, %d triangles" % (n, n, len(positions), len(tris)))

    # GeometryScript wants its own list types, convert the python lists first.
    lists = unreal.GeometryScript_List
    vlist = lists.convert_array_to_vector_list(positions)
    tlist = lists.convert_array_to_triangle_list(tris)
    mesh = unreal.DynamicMesh()
    mesh.add_vertices_to_mesh(vlist)
    mesh.add_triangles_to_mesh(tlist)
    log("dynamic mesh vertex count: %d, triangle count: %d" % (mesh.get_vertex_count(), mesh.get_triangle_count()))
    mesh.recompute_normals(unreal.GeometryScriptCalculateNormalsOptions())
    ok = True
    try:
        clist = lists.convert_array_to_color_list(colors)
        mesh.set_mesh_per_vertex_colors(clist)
    except Exception as e:  # keep going, the terrain is still usable without colors
        ok = False
        log("vertex colors FAILED: %s" % e)
    log("vertex colors set: %s" % ok)
    return mesh


def make_static_mesh(mesh, name):
    path = "%s/%s" % (LAKE_DIR, name)
    delete_if_exists(path)
    # No StaticMeshFactory in python: duplicate the engine plane and overwrite its geometry.
    sm = unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/Plane", path)
    if sm is None:
        raise RuntimeError("could not create static mesh asset %s" % path)
    terrain_mat = unreal.EditorAssetLibrary.load_asset("%s/M_LakeTerrain_Simple" % LAKE_DIR)
    opts = unreal.GeometryScriptCopyMeshToAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    # lightmap UV option is an enum in 5.8, pick the "do not generate" entry (static lighting is disabled in this project)
    enum_cls = unreal.GeometryScriptGenerateLightmapUVOptions
    members = [m for m in dir(enum_cls) if m.isupper()]
    log("lightmap UV enum members: %s" % members)
    off = [m for m in members if any(k in m for k in ("DO_NOT", "DONT", "NONE", "NO_"))]
    if off:
        opts.set_editor_property("generate_lightmap_u_vs", getattr(enum_cls, off[0]))
    if terrain_mat:
        opts.set_editor_property("replace_materials", True)
        opts.set_editor_property("new_materials", [terrain_mat])
        opts.set_editor_property("new_material_slot_names", [unreal.Name("Terrain")])
    lod = unreal.GeometryScriptMeshWriteLOD(False, 0)
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, sm, opts, lod)
    # walk and cast on the real triangles
    body = sm.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    unreal.EditorAssetLibrary.save_asset(path)
    log("saved %s" % path)
    return sm


def new_material(name):
    path = "%s/%s" % (LAKE_DIR, name)
    delete_if_exists(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, LAKE_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        raise RuntimeError("could not create material %s" % path)
    return mat, path


def build_terrain_material():
    """Base color from world height (no vertex colors needed): lake bed -> sand strip -> grass -> forest floor."""
    mat, path = new_material("M_LakeTerrain_Simple")
    lib = unreal.MaterialEditingLibrary
    xs = [-1400]

    def node(cls, x, y):
        return lib.create_material_expression(mat, cls, x, y)

    def const(v, x, y):
        n = node(unreal.MaterialExpressionConstant, x, y)
        n.set_editor_property("r", float(v))
        return n

    def color(rgb, x, y):
        n = node(unreal.MaterialExpressionConstant3Vector, x, y)
        n.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        return n

    def link(src, dst, pin):
        ok = lib.connect_material_expressions(src, "", dst, pin)
        if not ok:
            log("LINK FAILED: %s -> %s.%s" % (src.get_class().get_name(), dst.get_class().get_name(), pin))
        return ok

    def ramp(z, a, b, x, y):
        """saturate((z - a) / (b - a))"""
        sub = node(unreal.MaterialExpressionSubtract, x, y)
        link(z, sub, "A")
        link(const(a, x - 200, y + 40), sub, "B")
        div = node(unreal.MaterialExpressionDivide, x + 150, y)
        link(sub, div, "A")
        link(const(b - a, x - 50, y + 90), div, "B")
        sat = node(unreal.MaterialExpressionSaturate, x + 300, y)
        link(div, sat, "")      # single-input nodes use an empty pin name in UE 5.8
        return sat

    def lerp(a, b, alpha, x, y):
        n = node(unreal.MaterialExpressionLinearInterpolate, x, y)
        link(a, n, "A")
        link(b, n, "B")
        link(alpha, n, "Alpha")
        return n

    wp = node(unreal.MaterialExpressionWorldPosition, -1400, 0)
    zmask = node(unreal.MaterialExpressionComponentMask, -1200, 0)
    for ch, v in (("r", False), ("g", False), ("b", True), ("a", False)):
        zmask.set_editor_property(ch, v)
    link(wp, zmask, "")

    sand = color(terrain_colors()["sand"], -900, -300)
    grass = color(terrain_colors()["grass"], -900, -150)
    forest = color(terrain_colors()["forest"], -900, 0)
    bed = color(terrain_colors()["bed"], -900, 150)

    t_forest = ramp(zmask, 250.0, 700.0, -1000, 350)
    ground_tex = load_ground_textures()
    if ground_tex:
        # Real forest floor (Megascans 2K), projected from above in world space, two scales mixed to hide the tiling.
        wpxy = node(unreal.MaterialExpressionComponentMask, -1200, 900)
        for ch, v in (("r", True), ("g", True), ("b", False), ("a", False)):
            wpxy.set_editor_property(ch, v)
        link(wp, wpxy, "")

        def uv(scale_cm, y):
            d = node(unreal.MaterialExpressionDivide, -1000, y)
            link(wpxy, d, "A")
            link(const(scale_cm, -1150, y + 60), d, "B")
            return d

        def sample(tex, coords, sampler_type, x, y):
            s = node(unreal.MaterialExpressionTextureSample, x, y)
            s.set_editor_property("texture", tex)
            s.set_editor_property("sampler_type", sampler_type)
            for pin in ("Coordinates", "UVs"):
                if lib.connect_material_expressions(coords, "", s, pin):
                    return s
            log("LINK FAILED: coordinates -> texture sample")
            return s

        uv_a, uv_b = uv(GROUND_TILE_CM, 900), uv(GROUND_TILE_CM * 5.9, 1050)
        col_a = sample(ground_tex["BaseColor"], uv_a, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -800, 900)
        col_b = sample(ground_tex["BaseColor"], uv_b, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -800, 1050)
        mixed = lerp(col_a, col_b, const(0.5, -650, 1100), -500, 950)
        # forest floor is darker on the hills
        dark = lerp(const(0.80, -650, 1250), const(0.45, -650, 1300), t_forest, -500, 1250)
        # the Megascans floor is pale tan, tint it toward a meadow green so distant banks do not look white
        tint = color((0.82, 1.0, 0.62), -500, 1330)
        tinted = node(unreal.MaterialExpressionMultiply, -350, 1300)
        link(mixed, tinted, "A")
        link(tint, tinted, "B")
        mul = node(unreal.MaterialExpressionMultiply, -300, 1000)
        link(tinted, mul, "A")
        link(dark, mul, "B")
        base = mul
        # sand keeps the ground texture's light/dark detail (luminance), so the beach is not a flat colour
        lum = node(unreal.MaterialExpressionDotProduct, -500, 1100)
        link(mixed, lum, "A")
        link(color((0.30, 0.59, 0.11), -650, 1150), lum, "B")
        lum_gain = node(unreal.MaterialExpressionMultiply, -350, 1100)
        link(lum, lum_gain, "A")
        link(const(5.0, -500, 1180), lum_gain, "B")
        sand_gain = node(unreal.MaterialExpressionAdd, -200, 1100)
        link(lum_gain, sand_gain, "A")
        link(const(0.45, -350, 1180), sand_gain, "B")
        nrm = sample(ground_tex["Normal"], uv_a, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -800, 1400)
        lib.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
        rgh = sample(ground_tex["Roughness"], uv_a, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, -800, 1550)
        ground_rough = rgh
    else:
        base = lerp(grass, forest, t_forest, -500, -100)
        ground_rough = None
        sand_gain = None
    # beach: wet dark sand at the water line, dry sand above it, fading into the forest floor 35 cm above the water
    wet = color(terrain_colors()["wet_sand"], -900, -450)
    t_wet_up = ramp(zmask, WATER_Z, WATER_Z + 14.0, -1000, 800)
    t_wet = node(unreal.MaterialExpressionOneMinus, -650, 800)
    link(t_wet_up, t_wet, "")
    sand_mix = lerp(sand, wet, t_wet, -600, -300)
    if sand_gain is not None:
        sand_col = node(unreal.MaterialExpressionMultiply, -450, -300)
        link(sand_mix, sand_col, "A")
        link(sand_gain, sand_col, "B")
    else:
        sand_col = sand_mix
    t_up = ramp(zmask, WATER_Z, WATER_Z + 35.0, -1000, 500)
    t_sand = node(unreal.MaterialExpressionOneMinus, -650, 500)
    link(t_up, t_sand, "")
    with_sand = lerp(base, sand_col, t_sand, -300, -100)
    # lake bed: gets darker the deeper it is below the water line
    t_down = ramp(zmask, WATER_Z, WATER_Z - 300.0, -1000, 650)
    final = lerp(with_sand, bed, t_down, -100, -100)
    lib.connect_material_property(final, "", unreal.MaterialProperty.MP_BASE_COLOR)

    if ground_rough is not None:
        lib.connect_material_property(ground_rough, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        lib.connect_material_property(const(0.92, -100, 200), "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("saved %s" % path)


GROUND_TILE_CM = 220.0   # one Forest Floor texture covers 2 m x 2 m


def load_ground_textures():
    """Returns {'BaseColor','Normal','Roughness'} textures if the Forest Floor import exists, else None."""
    out = {}
    for m in ("BaseColor", "Normal", "Roughness"):
        t = unreal.EditorAssetLibrary.load_asset("/Game/Lake/Ground/T_Forest_Floor_%s" % m)
        if t is None:
            return None
        out[m] = t
    return out


def terrain_colors():
    return {"bed": (0.10, 0.085, 0.06), "sand": (0.27, 0.23, 0.16), "wet_sand": (0.11, 0.085, 0.055),
            "grass": (0.09, 0.15, 0.05), "forest": (0.06, 0.09, 0.04)}


def build_water_material():
    mat, path = new_material("M_LakeWater_SLW")
    lib = unreal.MaterialEditingLibrary
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)

    base = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, -250)
    base.set_editor_property("constant", unreal.LinearColor(0.010, 0.030, 0.035, 1.0))
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, -80)
    rough.set_editor_property("r", 0.06)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    out = lib.create_material_expression(mat, unreal.MaterialExpressionSingleLayerWaterMaterialOutput, -300, 200)
    scat = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, 150)
    scat.set_editor_property("constant", unreal.LinearColor(0.006, 0.012, 0.014, 1.0))   # scattering coefficients
    absr = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -700, 300)
    absr.set_editor_property("constant", unreal.LinearColor(0.16, 0.045, 0.025, 1.0))    # absorption (red fades fastest)
    phase = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -700, 450)
    phase.set_editor_property("r", 0.0)
    results = []
    for src, pin in [(scat, "ScatteringCoefficients"), (absr, "AbsorptionCoefficients"), (phase, "PhaseG")]:
        try:
            results.append((pin, lib.connect_material_expressions(src, "", out, pin)))
        except Exception as e:
            results.append((pin, "ERR %s" % e))
    log("SLW output pin connections: %s" % results)
    # connect the output node to the material's single layer water input
    mp_names = [n for n in dir(unreal.MaterialProperty) if n.startswith("MP_") and ("WATER" in n or "SINGLE" in n)]
    log("water-related material properties: %s" % mp_names)
    connected = False
    for n in mp_names:
        try:
            if lib.connect_material_property(out, "", getattr(unreal.MaterialProperty, n)):
                connected = True
                log("connected SLW output to %s" % n)
                break
        except Exception as e:
            log("connect to %s ERR %s" % (n, e))
    log("SLW output connected to material: %s" % connected)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("saved %s" % path)


def main():
    if not unreal.EditorAssetLibrary.does_directory_exist(LAKE_DIR):
        unreal.EditorAssetLibrary.make_directory(LAKE_DIR)
    steps = [
        ("terrain material", build_terrain_material),
        ("water material", build_water_material),
        ("terrain mesh", lambda: make_static_mesh(build_terrain(), "SM_LakeTerrain")),
    ]
    for label, fn in steps:
        try:
            fn()
            log("OK: %s" % label)
        except Exception as e:
            log("FAILED: %s -> %s" % (label, e))


if __name__ == "__main__":
    main()
