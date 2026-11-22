# Pike Hunter - builds /Game/Lake/Lvl_Lake01: terrain, water, sun, sky, fog, player start.
# Run AFTER build_lake_assets.py. Idempotent (the level asset is recreated). Editor must be closed.
import importlib.util
import math
import unreal

LEVEL_PATH = "/Game/Lake/Lvl_Lake01"

# Reuse the terrain height function from the assets script (same file, so the shape always matches).
_spec = importlib.util.spec_from_file_location("build_lake_assets", "D:/pike-hunter/Tools/ue_python/build_lake_assets.py")
terrain = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(terrain)

PLAYER_XY = (0.0, 2400.0)
WATER_SCALE = (1.8, 1.5, 1.0)     # BP_FishingWater box is 5000 x 5000 x 150 half-extent by default


def log(msg):
    unreal.log("[lake_level] " + str(msg))


def spawn(actor_cls, loc, rot=(0.0, 0.0, 0.0)):
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    return sub.spawn_actor_from_class(actor_cls, unreal.Vector(*loc), unreal.Rotator(rot[2], rot[0], rot[1]))  # (roll, pitch, yaw)


def main():
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL_PATH):
        # Re-run: open the existing level and remove only the actors this script creates.
        ok = lvl_sub.load_level(LEVEL_PATH)
        log("load_level: %s" % ok)
        mine = {"LakeTerrain", "LakeWater", "Sun", "SkyAtmosphere", "SkyLight", "HeightFog", "PlayerStart"}
        removed = 0
        for act in actor_sub.get_all_level_actors():
            if act.get_actor_label() in mine:
                actor_sub.destroy_actor(act)
                removed += 1
        log("removed %d old actors" % removed)
    else:
        ok = lvl_sub.new_level(LEVEL_PATH)
        log("new_level: %s" % ok)
    if not ok:
        raise RuntimeError("could not create or load level")

    # --- terrain ---
    terrain_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Lake/SM_LakeTerrain")
    a = spawn(unreal.StaticMeshActor, (0.0, 0.0, 0.0))
    a.set_actor_label("LakeTerrain")
    comp = a.get_editor_property("static_mesh_component")
    comp.set_static_mesh(terrain_mesh)
    # The mesh was made from a duplicated engine plane, so assign the terrain material explicitly (asset and actor).
    terrain_mat = unreal.EditorAssetLibrary.load_asset("/Game/Lake/M_LakeTerrain_Simple")
    terrain_mesh.set_material(0, terrain_mat)
    comp.set_material(0, terrain_mat)
    unreal.EditorAssetLibrary.save_asset("/Game/Lake/SM_LakeTerrain")
    log("terrain actor placed, material slot 0 = %s" % comp.get_material(0).get_name())

    # --- water (BP_FishingWater = gameplay volume + visible surface) ---
    bp_cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/Fishing/BP_FishingWater")
    cx, cy = terrain.LAKE_CENTER
    water = spawn(bp_cls, (cx, cy, terrain.WATER_Z - 150.0))   # box top face (center + 150) = water surface
    water.set_actor_label("LakeWater")
    water.set_actor_scale3d(unreal.Vector(*WATER_SCALE))
    water_mat = unreal.EditorAssetLibrary.load_asset("/Game/Lake/M_LakeWater_SLW")
    for c in water.get_components_by_class(unreal.StaticMeshComponent):
        c.set_material(0, water_mat)
    log("water placed, surface z = %.1f" % terrain.WATER_Z)

    # --- sun, sky, fog (values taken from the template level, evening angle) ---
    sun = spawn(unreal.DirectionalLight, (0.0, 0.0, 800.0), rot=(-22.0, 250.0, 0.0))
    sun.set_actor_label("Sun")
    lc = sun.get_editor_property("light_component")
    lc.set_editor_property("intensity", 6.0)
    lc.set_editor_property("use_temperature", True)
    lc.set_editor_property("temperature", 5600.0)
    lc.set_editor_property("atmosphere_sun_light", True)
    sky_atm = spawn(unreal.SkyAtmosphere, (0.0, 0.0, 500.0))
    sky_atm.set_actor_label("SkyAtmosphere")
    sky_light = spawn(unreal.SkyLight, (0.0, 0.0, 600.0))
    sky_light.set_actor_label("SkyLight")
    sl = sky_light.get_editor_property("light_component")
    sl.set_editor_property("real_time_capture", True)
    sl.set_editor_property("intensity", 1.0)
    fog = spawn(unreal.ExponentialHeightFog, (0.0, 0.0, 0.0))
    fog.set_actor_label("HeightFog")
    fc = fog.get_editor_property("component")
    fc.set_editor_property("fog_density", 0.012)
    fc.set_editor_property("fog_height_falloff", 0.2)
    log("sun, sky atmosphere, sky light, fog placed")

    # --- player start on the south shore looking at the lake (+Y) ---
    z, _ = terrain.height_and_color(*PLAYER_XY)
    ps = spawn(unreal.PlayerStart, (PLAYER_XY[0], PLAYER_XY[1], z + 100.0), rot=(0.0, 90.0, 0.0))
    ps.set_actor_label("PlayerStart")
    log("player start z = %.1f" % (z + 100.0))

    lvl_sub.save_current_level()
    log("level saved: %s" % LEVEL_PATH)


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
