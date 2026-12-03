# Pike Hunter - world realism pass 1: imports CC0 ambientCG PBR textures (Saved/TexSrc, see docs/POLISH_PLAN.md) and rebuilds, IN PLACE
# (the asset is not deleted, so every mesh/actor that references it keeps working):
#   /Game/Lake/M_LakeTerrain_Simple  - real sand shore (wet near the waterline), grass meadow, pebble lake bed, forest floor on the hills
#   /Game/Boats/M_Dock_Wood          - weathered dark wood for the pier (world-projected, per-object random offset so planks differ)
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import unreal

SRC = "D:/pike-hunter/PikeHunter/Saved/TexSrc/"
TEX_DIR = "/Game/Lake/Ground"
LAKE_DIR = "/Game/Lake"
BOAT_DIR = "/Game/Boats"
WATER_Z = -10.0

# (asset prefix, source folder, base name) ; maps imported: Color (sRGB), NormalDX (normal map), Roughness (linear)
SETS = [
    ("T_Sand", "Ground054", "Ground054_1K-JPG"),
    ("T_Grass", "Grass005", "Grass005_1K-JPG"),
    ("T_Gravel", "Gravel041", "Gravel041_1K-JPG"),
    ("T_Wood", "Wood062", "Wood062_1K-JPG"),
]
lib = unreal.MaterialEditingLibrary


def log(m):
    unreal.log("[world_mats] " + str(m))


def import_tex(path, dest_dir, name, kind):
    full = "%s/%s" % (dest_dir, name)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest_dir)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.EditorAssetLibrary.load_asset(full)
    if tex is None:
        raise RuntimeError("import failed: " + path)
    tex.set_editor_property("never_stream", True)   # 1K textures: keep all mips resident (no blurry first frames)
    if kind == "color":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "normal":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    else:
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    unreal.EditorAssetLibrary.save_asset(full)
    return tex


def import_all():
    out = {}
    for prefix, folder, base in SETS:
        d = {}
        d["color"] = import_tex(SRC + "%s/%s_Color.jpg" % (folder, base), TEX_DIR, prefix + "_BaseColor", "color")
        d["normal"] = import_tex(SRC + "%s/%s_NormalDX.jpg" % (folder, base), TEX_DIR, prefix + "_Normal", "normal")
        if prefix != "T_Grass":
            d["rough"] = import_tex(SRC + "%s/%s_Roughness.jpg" % (folder, base), TEX_DIR, prefix + "_Roughness", "rough")
        out[prefix] = d
        log("imported " + prefix)
    return out


class G:
    """Tiny material graph helper."""

    def __init__(self, mat):
        self.mat = mat

    def node(self, cls, x, y):
        return lib.create_material_expression(self.mat, cls, x, y)

    def const(self, v, x=0, y=0):
        n = self.node(unreal.MaterialExpressionConstant, x, y)
        n.set_editor_property("r", float(v))
        return n

    def color(self, rgb, x=0, y=0):
        n = self.node(unreal.MaterialExpressionConstant3Vector, x, y)
        n.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        return n

    def link(self, src, dst, pin, src_pin=""):
        ok = lib.connect_material_expressions(src, src_pin, dst, pin)
        if not ok:
            log("LINK FAILED %s -> %s.%s" % (src.get_class().get_name(), dst.get_class().get_name(), pin))
        return dst

    def bin(self, cls, a, b, x=0, y=0):
        n = self.node(cls, x, y)
        self.link(a, n, "A")
        self.link(b, n, "B")
        return n

    def mul(self, a, b, x=0, y=0):
        return self.bin(unreal.MaterialExpressionMultiply, a, b, x, y)

    def add(self, a, b, x=0, y=0):
        return self.bin(unreal.MaterialExpressionAdd, a, b, x, y)

    def sub(self, a, b, x=0, y=0):
        return self.bin(unreal.MaterialExpressionSubtract, a, b, x, y)

    def div(self, a, b, x=0, y=0):
        return self.bin(unreal.MaterialExpressionDivide, a, b, x, y)

    def lerp(self, a, b, alpha, x=0, y=0):
        n = self.node(unreal.MaterialExpressionLinearInterpolate, x, y)
        self.link(a, n, "A")
        self.link(b, n, "B")
        self.link(alpha, n, "Alpha")
        return n

    def one_minus(self, a, x=0, y=0):
        n = self.node(unreal.MaterialExpressionOneMinus, x, y)
        self.link(a, n, "")
        return n

    def saturate(self, a, x=0, y=0):
        n = self.node(unreal.MaterialExpressionSaturate, x, y)
        self.link(a, n, "")
        return n

    def mask(self, a, r, g, b, aa, x=0, y=0):
        n = self.node(unreal.MaterialExpressionComponentMask, x, y)
        for ch, v in (("r", r), ("g", g), ("b", b), ("a", aa)):
            n.set_editor_property(ch, v)
        self.link(a, n, "")
        return n

    def ramp(self, z, a, b, x=0, y=0):
        """saturate((z - a) / (b - a))"""
        return self.saturate(self.div(self.sub(z, self.const(a)), self.const(b - a)))

    def sample(self, tex, uv, kind, x=0, y=0):
        s = self.node(unreal.MaterialExpressionTextureSample, x, y)
        s.set_editor_property("texture", tex)
        s.set_editor_property("sampler_type", {
            "color": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
            "normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
            "rough": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
        }[kind])
        for pin in ("Coordinates", "UVs"):
            if lib.connect_material_expressions(uv, "", s, pin):
                return s
        log("LINK FAILED coordinates -> sample")
        return s


def clear_material(path):
    mat = unreal.EditorAssetLibrary.load_asset(path)
    if mat is None:
        raise RuntimeError("missing material " + path)
    lib.delete_all_material_expressions(mat)
    return mat


def build_terrain(tex):
    path = LAKE_DIR + "/M_LakeTerrain_Simple"
    mat = clear_material(path)
    g = G(mat)
    wp = g.node(unreal.MaterialExpressionWorldPosition, -2400, 0)
    z = g.mask(wp, False, False, True, False, -2200, 0)
    xy = g.mask(wp, True, True, False, False, -2200, 400)

    def uv(scale):
        return g.div(xy, g.const(scale))

    sand_a = g.sample(tex["T_Sand"]["color"], uv(110.0), "color")
    sand_b = g.sample(tex["T_Sand"]["color"], uv(900.0), "color")
    sand = g.lerp(sand_a, sand_b, g.const(0.45))
    grass_a = g.sample(tex["T_Grass"]["color"], uv(85.0), "color")
    grass_b = g.sample(tex["T_Grass"]["color"], uv(700.0), "color")
    grass = g.lerp(grass_a, grass_b, g.const(0.5))
    gravel_a = g.sample(tex["T_Gravel"]["color"], uv(90.0), "color")
    gravel_b = g.sample(tex["T_Gravel"]["color"], uv(600.0), "color")
    gravel = g.lerp(gravel_a, gravel_b, g.const(0.4))
    forest_floor = unreal.EditorAssetLibrary.load_asset("/Game/Lake/Ground/T_Forest_Floor_BaseColor")
    forest_a = g.sample(forest_floor, uv(220.0), "color")
    forest_b = g.sample(forest_floor, uv(1300.0), "color")
    forest = g.lerp(forest_a, forest_b, g.const(0.5))

    # border breakup: the grass texture's brightness shifts the sand/grass height threshold by +-25 cm
    breakup = g.mul(g.sub(g.mask(grass_a, True, False, False, False), g.const(0.12)), g.const(220.0))
    zb = g.add(z, breakup)

    # tints so everything sits in the same sunny-meadow colour space
    grass_t = g.mul(grass, g.color((0.62, 0.64, 0.42)))
    forest_t = g.mul(g.mul(forest, g.color((0.70, 0.85, 0.50))), g.const(0.62))
    t_forest = g.ramp(z, 250.0, 700.0)
    land = g.lerp(grass_t, forest_t, t_forest)

    # sand strip: dry sand fading into grass about 60 cm above the water; wet and darker right at the waterline
    t_up = g.ramp(zb, WATER_Z + 6.0, WATER_Z + 40.0)
    t_sand = g.one_minus(t_up)
    wet = g.one_minus(g.ramp(z, WATER_Z, WATER_Z + 22.0))
    sand_dry = g.mul(g.mul(sand, g.color((0.92, 0.88, 0.80))), g.const(1.05))
    sand_wet = g.mul(sand, g.const(0.38))
    sand_col = g.lerp(sand_dry, sand_wet, wet)
    with_sand = g.lerp(land, sand_col, t_sand)
    # underwater: pebbles, darker with depth
    t_down = g.ramp(z, WATER_Z, WATER_Z - 40.0)
    deep = g.ramp(z, WATER_Z - 40.0, WATER_Z - 330.0)
    gravel_col = g.lerp(g.mul(gravel, g.const(0.55)), g.mul(gravel, g.const(0.16)), deep)
    final = g.lerp(with_sand, gravel_col, t_down)
    lib.connect_material_property(final, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # normals: sand / grass / gravel / forest floor, mixed with the same weights
    n_sand = g.sample(tex["T_Sand"]["normal"], uv(110.0), "normal")
    n_grass = g.sample(tex["T_Grass"]["normal"], uv(85.0), "normal")
    n_gravel = g.sample(tex["T_Gravel"]["normal"], uv(90.0), "normal")
    n_forest = g.sample(unreal.EditorAssetLibrary.load_asset("/Game/Lake/Ground/T_Forest_Floor_Normal"), uv(220.0), "normal")
    n_land = g.lerp(n_grass, n_forest, t_forest)
    n_ws = g.lerp(n_land, n_sand, t_sand)
    n_all = g.lerp(n_ws, n_gravel, t_down)
    lib.connect_material_property(n_all, "RGB", unreal.MaterialProperty.MP_NORMAL)

    # roughness: wet sand is shiny-ish, dry sand / grass are matte
    r_land = g.const(0.93)
    r_sand = g.lerp(g.const(0.92), g.const(0.5), wet)
    r_ws = g.lerp(r_land, r_sand, t_sand)
    r_all = g.lerp(r_ws, g.const(0.78), t_down)
    lib.connect_material_property(r_all, "", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("terrain material rebuilt")


def build_dock_wood(tex):
    path = BOAT_DIR + "/M_Dock_Wood"
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Dock_Wood", BOAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    else:
        mat = clear_material(path)
    g = G(mat)
    wp = g.node(unreal.MaterialExpressionWorldPosition, -1800, 0)
    nrm = g.node(unreal.MaterialExpressionVertexNormalWS, -1800, 300)
    ap = g.node(unreal.MaterialExpressionActorPositionWS, -1800, 600)
    nz = g.mask(nrm, False, False, True, False, -1600, 300)
    abs_nz = g.node(unreal.MaterialExpressionAbs, -1500, 300)
    g.link(nz, abs_nz, "")
    top_w = g.saturate(g.mul(g.sub(abs_nz, g.const(0.4)), g.const(5.0)))   # 1 on horizontal faces, 0 on vertical faces
    # per-object random offset from the actor position, in grain-space (u runs along the grain = along the board)
    off_u = g.mul(g.mask(ap, True, False, False, False), g.const(0.0137))
    off_v = g.mul(g.mask(ap, False, True, False, False), g.const(0.0291))
    off = g.node(unreal.MaterialExpressionAppendVector, -1500, 600)
    g.link(off_u, off, "A")
    g.link(off_v, off, "B")
    x = g.mask(wp, True, False, False, False, -1600, 0)
    y = g.mask(wp, False, True, False, False, -1600, 100)
    zz = g.mask(wp, False, False, True, False, -1600, 200)
    # boards run along world X on the deck (u = x); on vertical faces u follows the horizontal axis, v = z
    uv_top = g.node(unreal.MaterialExpressionAppendVector, -1400, 0)
    g.link(x, uv_top, "A")
    g.link(y, uv_top, "B")
    uv_side = g.node(unreal.MaterialExpressionAppendVector, -1400, 120)
    g.link(g.add(x, y), uv_side, "A")
    g.link(zz, uv_side, "B")
    uv_mix = g.lerp(uv_side, uv_top, top_w)
    uv = g.add(g.div(uv_mix, g.const(190.0)), off)
    col = g.sample(tex["T_Wood"]["color"], uv, "color")
    lib.connect_material_property(g.mul(col, g.const(0.85)), "", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(g.sample(tex["T_Wood"]["normal"], uv, "normal"), "RGB", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(g.sample(tex["T_Wood"]["rough"], uv, "rough"), "R", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("dock wood material built")


def main():
    if not unreal.EditorAssetLibrary.does_directory_exist(TEX_DIR):
        unreal.EditorAssetLibrary.make_directory(TEX_DIR)
    tex = import_all()
    for label, fn in (("terrain", build_terrain), ("dock wood", build_dock_wood)):
        try:
            fn(tex)
        except Exception as e:
            import traceback
            log("FAILED %s: %s" % (label, e))
            log(traceback.format_exc())


main()
