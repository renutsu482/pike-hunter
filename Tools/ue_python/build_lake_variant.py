# Pike Hunter - builds Misty Lake (Lvl_Lake02) or Deep Lake (Lvl_Lake03) from the same generator as Lvl_Lake01.
# Usage (editor closed):  $env:PIKE_LAKE = "lake_02"; powershell -File Tools\run_ue_python.ps1 -Script Tools\ue_python\build_lake_variant.py
# Needs Lvl_Lake01's shared assets (M_LakeTerrain_Simple, M_LakeWater_SLW, forest/rock imports) to exist already.
import importlib.util
import os
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"


def log(m):
    unreal.log("[lake_variant] " + str(m))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    key = os.environ.get("PIKE_LAKE", "lake_02")
    cfg = load("lake_configs", BASE + "lake_configs.py").VARIANTS[key]
    log("building %s -> %s" % (key, cfg["level"]))

    # 1) terrain mesh (shares the terrain / water materials of Lake 01)
    assets = load("variant_assets", BASE + "build_lake_assets.py")
    assets.HALF_SIZE = cfg["half_size"]
    assets.CELLS = cfg["cells"]
    assets.LAKE_CENTER = cfg["center"]
    assets.LAKE_RADII = cfg["radii"]
    assets.LAKE_DEPTH = cfg["depth"]
    assets.HILL_HEIGHT = cfg["hills"]
    assets.make_static_mesh(assets.build_terrain(), cfg["mesh"])

    # 2) level (same builder as Lake 01, the knobs below differ)
    lvl = load("variant_level", BASE + "build_lake_level.py")
    for attr in ("HALF_SIZE", "CELLS", "LAKE_CENTER", "LAKE_RADII", "LAKE_DEPTH", "HILL_HEIGHT"):
        setattr(lvl.terrain, attr, getattr(assets, attr))
    lvl.LEVEL_PATH = cfg["level"]
    lvl.TERRAIN_MESH = cfg["mesh"]
    lvl.PLAYER_XY = cfg["player_xy"]
    lvl.WATER_SCALE = cfg["water_scale"]
    lvl.SUN_ROT = cfg["sun_rot"]
    lvl.SUN_INTENSITY = cfg["sun_intensity"]
    lvl.SKY_LIGHT_INTENSITY = cfg["sky_intensity"]
    lvl.FOG_DENSITY = cfg["fog_density"]
    lvl.FOG_FALLOFF = cfg["fog_falloff"]
    lvl.FOG_COLOR = cfg["fog_color"]
    lvl.FOG_START_DISTANCE = cfg["fog_start"]
    lvl.FOREST_SEED = cfg["forest_seed"]
    lvl.ROCK_SEED = cfg["rock_seed"]
    lvl.TREE_GRID = cfg["tree_grid"]
    lvl.SHORE_CLEAR_R = cfg.get("shore_clear_r", lvl.SHORE_CLEAR_R)
    lvl.main()
    log("done: %s" % key)


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
