# Pike Hunter - builds Misty Lake (Lvl_Lake02) or Deep Lake (Lvl_Lake03) from the same generator as Lvl_Lake01.
# Usage (editor closed):  $env:PIKE_LAKE = "lake_02"; powershell -File Tools\run_ue_python.ps1 -Script Tools\ue_python\build_lake_variant.py
# Needs Lvl_Lake01's shared assets (M_LakeTerrain_Simple, M_LakeWater_SLW, forest/rock imports) to exist already.
import importlib.util
import os
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"

VARIANTS = {
    # Misty Lake: small enclosed basin, shallow, thick low fog, early light, dense forest, many rocks on the shore.
    "lake_02": dict(
        level="/Game/Lake/Lvl_Lake02", mesh="SM_Lake02Terrain",
        half_size=22000.0, cells=440,
        center=(0.0, 7500.0), radii=(5200.0, 4300.0), depth=320.0, hills=1500.0,
        water_scale=(1.45, 1.2, 1.0), player_xy=(0.0, 2600.0),
        sun_rot=(-18.0, 330.0, 0.0), sun_intensity=4.5, sky_intensity=1.2,
        fog_density=0.018, fog_falloff=0.35, fog_color=(0.34, 0.40, 0.46), fog_start=0.0,
        forest_seed=21, rock_seed=33, tree_grid=760.0,
    ),
    # Deep Lake: big open lake, deep water, long views, lighter forest.
    "lake_03": dict(
        level="/Game/Lake/Lvl_Lake03", mesh="SM_Lake03Terrain",
        half_size=32000.0, cells=520,
        center=(0.0, 13000.0), radii=(11000.0, 8500.0), depth=1400.0, hills=1300.0,
        water_scale=(2.3, 1.85, 1.0), player_xy=(0.0, 2800.0),
        sun_rot=(-35.0, 315.0, 0.0), sun_intensity=6.5, sky_intensity=1.0,
        fog_density=0.004, fog_falloff=0.15, fog_color=None, fog_start=0.0,
        forest_seed=41, rock_seed=55, tree_grid=1050.0,
    ),
}


def log(m):
    unreal.log("[lake_variant] " + str(m))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    key = os.environ.get("PIKE_LAKE", "lake_02")
    cfg = VARIANTS[key]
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
    lvl.main()
    log("done: %s" % key)


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
