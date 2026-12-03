# Pike Hunter - replaces the visible lake surface with the Water plugin (AWaterZone + AWaterBodyLake) in the three lake levels and the menu level.
#   * the shoreline spline follows the real terrain waterline (terrain height == WATER_Z) of each lake
#   * the terrain static mesh gets a WaterTerrainComponent so the water info texture (depth / shore blending / foam) sees it
#   * the old single layer water plane (BP_FishingWater "LakeWater") stays for gameplay (lure overlap) but is no longer rendered
# Idempotent (removes "PikeWaterZone" / "PikeWaterLake" first). Env PIKE_LAKE = lake_01 | lake_02 | lake_03 | menu (default: all).
# Run with Tools\run_ue_python.ps1 (editor closed).
import importlib.util
import math
import os
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"
LEVELS = {
    "lake_01": "/Game/Lake/Lvl_Lake01",
    "lake_02": "/Game/Lake/Lvl_Lake02",
    "lake_03": "/Game/Lake/Lvl_Lake03",
    "menu": "/Game/Menu/Lvl_MainMenu",
}
WATER_MI = "/Game/Lake/MI_LakeWater"
ZONE_RES = 2048
SPLINE_POINTS = 40


def log(m):
    unreal.log("[water_bodies] " + str(m))


def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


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


def shore_points(terrain, n):
    """Points on the waterline (terrain z == WATER_Z) along n rays from the lake centre."""
    cx, cy = terrain.LAKE_CENTER
    big = max(terrain.LAKE_RADII) * 2.2
    pts = []
    for k in range(n):
        a = 2.0 * math.pi * k / n
        dx, dy = math.cos(a), math.sin(a)
        lo, hi = 0.0, big                       # lo is under water, hi is on land
        for _ in range(40):
            mid = 0.5 * (lo + hi)
            z = terrain.height_and_color(cx + dx * mid, cy + dy * mid)[0]
            if z < terrain.WATER_Z:
                lo = mid
            else:
                hi = mid
        d = 0.5 * (lo + hi)
        pts.append((cx + dx * d, cy + dy * d))
    return pts


def ensure_water_mi():
    """Material instance of the plugin's lake water material, tuned for the project (created once, tuned by tune_water.py)."""
    if unreal.EditorAssetLibrary.does_asset_exist(WATER_MI):
        return unreal.EditorAssetLibrary.load_asset(WATER_MI)
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Water/Materials"], True)   # plugin content is not scanned yet in a commandlet
    parent = unreal.EditorAssetLibrary.load_asset("/Water/Materials/WaterSurface/Water_Material_Lake")
    if parent is None:
        raise RuntimeError("Water_Material_Lake not found (is the Water plugin enabled?)")
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mi = tools.create_asset("MI_LakeWater", "/Game/Lake", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", parent)
    unreal.EditorAssetLibrary.save_asset(WATER_MI)
    return mi


def build(key):
    terrain = terrain_for(key)
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not lvl_sub.load_level(LEVELS[key]):
        raise RuntimeError("could not load " + LEVELS[key])
    for a in eas.get_all_level_actors():
        if a.get_actor_label() in ("PikeWaterZone", "PikeWaterLake"):
            eas.destroy_actor(a)

    cx, cy = terrain.LAKE_CENTER
    wz = terrain.WATER_Z
    rx, ry = terrain.LAKE_RADII
    mi = ensure_water_mi()

    # ---- water zone: covers the lake plus a generous margin ----
    zone = eas.spawn_actor_from_class(unreal.WaterZone, unreal.Vector(cx, cy, wz))
    zone.set_actor_label("PikeWaterZone")
    ext = unreal.Vector2D(rx * 2.6, ry * 2.6)
    zone.set_editor_property("zone_extent", ext)
    zone.set_editor_property("render_target_resolution", unreal.IntPoint(ZONE_RES, ZONE_RES))
    log("%s: zone extent %s res %d" % (key, ext, ZONE_RES))

    # ---- lake body ----
    lake = eas.spawn_actor_from_class(unreal.WaterBodyLake, unreal.Vector(cx, cy, wz))
    lake.set_actor_label("PikeWaterLake")
    spline = lake.get_editor_property("spline_comp")
    spline.clear_spline_points(False)
    pts = shore_points(terrain, SPLINE_POINTS)
    for i, (x, y) in enumerate(pts):
        spline.add_spline_world_point(unreal.Vector(x, y, wz))
    for i in range(len(pts)):
        try:
            spline.set_spline_point_type(i, unreal.SplinePointType.CURVE, False)
        except Exception as e:
            log("point type ERR %s" % e)
            break
    spline.set_closed_loop(True, True)
    comp = lake.get_editor_property("water_body_component")
    comp.set_editor_property("water_material", mi)
    log("%s: lake body with %d spline points, water z %.1f" % (key, len(pts), wz))

    # ---- terrain feeds the water info texture ----
    added = False
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == "LakeTerrain":
            try:
                existing = a.get_components_by_class(unreal.WaterTerrainComponent)
                if not existing:
                    a.add_component_by_class(unreal.WaterTerrainComponent, False, unreal.Transform(), False)
                added = True
            except Exception as e:
                log("terrain component ERR %s" % e)
    log("%s: terrain registered as water terrain: %s" % (key, added))

    # ---- hide the old visual surface, keep the gameplay volume ----
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == "LakeWater":
            for c in a.get_components_by_class(unreal.StaticMeshComponent):
                c.set_editor_property("visible", False)
                c.set_editor_property("cast_shadow", False)
                c.set_editor_property("hidden_in_game", True)
            log("%s: old water surface hidden" % key)
    lvl_sub.save_current_level()
    log("%s: saved" % key)


def main():
    only = os.environ.get("PIKE_LAKE", "")
    keys = [only] if only else list(LEVELS.keys())
    for k in keys:
        try:
            build(k)
        except Exception as e:
            import traceback
            log("FAILED %s: %s" % (k, e))
            log(traceback.format_exc())


main()
