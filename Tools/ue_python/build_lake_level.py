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
# Per-lake knobs (build_lake_variant.py overrides these for Misty Lake / Deep Lake).
TERRAIN_MESH = "SM_LakeTerrain"
SUN_ROT = (-30.0, 320.0, 0.0)       # (pitch, yaw, roll); time-of-day overrides pitch at runtime
SUN_INTENSITY = 6.0
SKY_LIGHT_INTENSITY = 1.0
FOG_DENSITY = 0.005
FOG_FALLOFF = 0.2
FOG_COLOR = None                    # (r, g, b) linear inscattering colour, None = engine default
FOG_START_DISTANCE = 0.0


def log(msg):
    unreal.log("[lake_level] " + str(msg))


def spawn(actor_cls, loc, rot=(0.0, 0.0, 0.0)):
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    return sub.spawn_actor_from_class(actor_cls, unreal.Vector(*loc), unreal.Rotator(rot[2], rot[0], rot[1]))  # (roll, pitch, yaw)


TREE_ROOT = "/Game/PN_interactiveSpruceForest/Meshes"
FOREST_SEED = 7
TREE_GRID = 900.0            # candidate spacing (cm), jittered
SHORE_CLEAR_R = 1.28         # no trees closer than this to the lake (normalized radius)
PLAYER_CLEAR = 1600.0        # no trees within this distance (cm) of the player start
NEAR_HIGH_DIST = 6000.0      # use the high poly variants closer than this to the player, low poly beyond
TREE_CULL_END = 32000.0


def tree_pools():
    """Mesh variants by size class: ({'full': [(high, low), ...], 'half': [...], 'small': [...]})."""
    def load(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    pools = {"full": [], "half": [], "small": []}
    for n in (1, 2, 3):
        pools["full"].append((load("%s/full/high/spruce_full_0%d" % (TREE_ROOT, n)), load("%s/full/low/spruce_full_0%d_low" % (TREE_ROOT, n))))
    for n in (1, 2, 3, 4):
        pools["half"].append((load("%s/half/high/spruce_half_0%d" % (TREE_ROOT, n)), load("%s/half/low/spruce_half_0%d_low" % (TREE_ROOT, n))))
    for n in (3, 4, 5, 6, 7):    # skip the two tiniest saplings, they are not visible from far
        m = load("%s/small/spruce_small_0%d" % (TREE_ROOT, n))
        pools["small"].append((m, m))
    return pools


def foliage_type_for(mesh, cache):
    """One FoliageType asset per tree mesh, no collision (cheap), shadows on."""
    key = mesh.get_path_name()
    if key in cache:
        return cache[key]
    name = "FT_" + mesh.get_name()
    path = "/Game/Lake/Foliage/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        ft = unreal.EditorAssetLibrary.load_asset(path)
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        ft = tools.create_asset(name, "/Game/Lake/Foliage", unreal.FoliageType_InstancedStaticMesh, unreal.FoliageType_InstancedStaticMeshFactory())
    ft.set_editor_property("mesh", mesh)
    ft.set_editor_property("collision_with_world", False)
    ft.set_editor_property("cast_shadow", True)
    ft.set_editor_property("cast_dynamic_shadow", True)
    unreal.EditorAssetLibrary.save_asset(path)
    cache[key] = ft
    return ft


def place_forest():
    """Scatter spruces with the engine foliage system (InstancedFoliageActor, hierarchical instancing)."""
    import random
    rng = random.Random(FOREST_SEED)
    pools = tree_pools()
    cache = {}
    batches = {}            # foliage type -> [Transform]
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    count = 0
    half = terrain.HALF_SIZE - 800.0
    gx = -half
    while gx <= half:
        gy = -half
        while gy <= half:
            x = gx + rng.uniform(-0.4, 0.4) * TREE_GRID
            y = gy + rng.uniform(-0.4, 0.4) * TREE_GRID
            gy += TREE_GRID
            r = terrain.lake_r(x, y)
            if r < SHORE_CLEAR_R:
                continue
            if math.hypot(x - PLAYER_XY[0], y - PLAYER_XY[1]) < PLAYER_CLEAR:
                continue
            density = 0.12 + 0.80 * terrain.smoothstep(SHORE_CLEAR_R, 2.4, r)
            if rng.random() > density:
                continue
            z, _ = terrain.height_and_color(x, y)
            dist_player = math.hypot(x - PLAYER_XY[0], y - PLAYER_XY[1])
            kind = rng.choices(["full", "half", "small"], weights=[0.30, 0.30, 0.40])[0]
            high, low = rng.choice(pools[kind])
            mesh = high if dist_player < NEAR_HIGH_DIST else low
            if mesh is None:
                continue
            s = rng.uniform(0.85, 1.2)
            t = unreal.Transform(unreal.Vector(x, y, z - 10.0), unreal.Rotator(0.0, 0.0, rng.uniform(0.0, 360.0)), unreal.Vector(s, s, s))
            ft = foliage_type_for(mesh, cache)
            batches.setdefault(ft, []).append(t)
            count += 1
        gx += TREE_GRID
    for ft, transforms in batches.items():
        unreal.InstancedFoliageActor.add_instances(world, ft, transforms)
    log("forest: %d trees in %d foliage types" % (count, len(batches)))


ROCK_NAMES = ["SM_Granite_Rock", "SM_Nordic_Forest_Cluster_Rock_Small", "SM_Mossy_Rock_Formation"]
ROCK_SEED = 11
ROCK_GRID = 650.0


def place_rocks():
    """Rocks: a ring on the shore, some half sunk in the shallows, a few scattered in the forest."""
    import random
    rng = random.Random(ROCK_SEED)
    meshes = [unreal.EditorAssetLibrary.load_asset("/Game/Lake/Rocks/" + n) for n in ROCK_NAMES]
    if any(m is None for m in meshes):
        log("rock meshes not found, skipping rocks (run import_fab_assets.py)")
        return
    cache, batches = {}, {}
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    count = 0
    half = terrain.HALF_SIZE - 800.0
    gx = -half
    while gx <= half:
        gy = -half
        while gy <= half:
            x = gx + rng.uniform(-0.45, 0.45) * ROCK_GRID
            y = gy + rng.uniform(-0.45, 0.45) * ROCK_GRID
            gy += ROCK_GRID
            if math.hypot(x - PLAYER_XY[0], y - PLAYER_XY[1]) < 900.0:
                continue
            r = terrain.lake_r(x, y)
            if 1.0 <= r <= 1.12:
                p, smin, smax = 0.50, 1.0, 2.2          # shore ring
            elif 0.92 <= r < 1.0:
                p, smin, smax = 0.35, 0.9, 1.8          # half sunk in the shallows
            elif 1.5 <= r <= 3.4:
                p, smin, smax = 0.020, 1.2, 3.0         # forest
            else:
                continue
            if rng.random() > p:
                continue
            z, _ = terrain.height_and_color(x, y)
            mesh = rng.choices(meshes, weights=[0.4, 0.35, 0.25])[0]
            s = rng.uniform(smin, smax)
            sink = mesh.get_bounds().box_extent.z * s * 0.35      # bury a third so it sits in the ground
            tilt = rng.uniform(-6.0, 6.0)
            t = unreal.Transform(unreal.Vector(x, y, z - sink), unreal.Rotator(tilt, rng.uniform(-6.0, 6.0), rng.uniform(0.0, 360.0)), unreal.Vector(s, s, s))
            batches.setdefault(foliage_type_for(mesh, cache), []).append(t)
            count += 1
        gx += ROCK_GRID
    for ft, transforms in batches.items():
        unreal.InstancedFoliageActor.add_instances(world, ft, transforms)
    log("rocks: %d in %d types" % (count, len(batches)))


def main():
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if unreal.EditorAssetLibrary.does_asset_exist(LEVEL_PATH):
        # Re-run: open the existing level and remove only the actors this script creates.
        ok = lvl_sub.load_level(LEVEL_PATH)
        log("load_level: %s" % ok)
        mine = {"LakeTerrain", "LakeWater", "Sun", "SkyAtmosphere", "SkyLight", "HeightFog", "PlayerStart", "Forest"}
        removed = 0
        for act in actor_sub.get_all_level_actors():
            if act.get_actor_label() in mine or act.get_class().get_name() == "InstancedFoliageActor":
                actor_sub.destroy_actor(act)
                removed += 1
        log("removed %d old actors" % removed)
    else:
        ok = lvl_sub.new_level(LEVEL_PATH)
        log("new_level: %s" % ok)
    if not ok:
        raise RuntimeError("could not create or load level")

    # --- terrain ---
    terrain_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Lake/" + TERRAIN_MESH)
    a = spawn(unreal.StaticMeshActor, (0.0, 0.0, 0.0))
    a.set_actor_label("LakeTerrain")
    comp = a.get_editor_property("static_mesh_component")
    comp.set_static_mesh(terrain_mesh)
    # The mesh was made from a duplicated engine plane, so assign the terrain material explicitly (asset and actor).
    terrain_mat = unreal.EditorAssetLibrary.load_asset("/Game/Lake/M_LakeTerrain_Simple")
    terrain_mesh.set_material(0, terrain_mat)
    comp.set_material(0, terrain_mat)
    unreal.EditorAssetLibrary.save_asset("/Game/Lake/" + TERRAIN_MESH)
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
    sun = spawn(unreal.DirectionalLight, (0.0, 0.0, 800.0), rot=SUN_ROT)   # sun ahead-left of the player (looking +Y): side light, no backlight glare
    sun.set_actor_label("Sun")
    lc = sun.get_editor_property("light_component")
    lc.set_editor_property("intensity", SUN_INTENSITY)
    lc.set_editor_property("use_temperature", True)
    lc.set_editor_property("temperature", 5600.0)
    lc.set_editor_property("atmosphere_sun_light", True)
    lc.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)   # time-of-day rotates the sun at runtime
    sky_atm = spawn(unreal.SkyAtmosphere, (0.0, 0.0, 500.0))
    sky_atm.set_actor_label("SkyAtmosphere")
    sky_light = spawn(unreal.SkyLight, (0.0, 0.0, 600.0))
    sky_light.set_actor_label("SkyLight")
    sl = sky_light.get_editor_property("light_component")
    sl.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    sl.set_editor_property("real_time_capture", True)
    sl.set_editor_property("intensity", SKY_LIGHT_INTENSITY)
    fog = spawn(unreal.ExponentialHeightFog, (0.0, 0.0, 0.0))
    fog.set_actor_label("HeightFog")
    fc = fog.get_editor_property("component")
    fc.set_editor_property("fog_density", FOG_DENSITY)
    fc.set_editor_property("fog_height_falloff", FOG_FALLOFF)
    if FOG_START_DISTANCE:
        fc.set_editor_property("start_distance", FOG_START_DISTANCE)
    if FOG_COLOR is not None:
        done = False
        for prop in ("fog_inscattering_luminance", "inscattering_color"):
            try:
                fc.set_editor_property(prop, unreal.LinearColor(FOG_COLOR[0], FOG_COLOR[1], FOG_COLOR[2], 1.0))
                log("fog colour set via %s" % prop)
                done = True
                break
            except Exception as e:
                log("fog colour property %s not usable: %s" % (prop, e))
        if not done:
            log("fog colour left at the engine default")
    log("sun, sky atmosphere, sky light, fog placed")

    # --- player start on the south shore looking at the lake (+Y) ---
    z, _ = terrain.height_and_color(*PLAYER_XY)
    ps = spawn(unreal.PlayerStart, (PLAYER_XY[0], PLAYER_XY[1], z + 100.0), rot=(0.0, 90.0, 0.0))
    ps.set_actor_label("PlayerStart")
    log("player start z = %.1f" % (z + 100.0))

    # --- spruce forest (needs the Spruce Forest Fab pack added to the project, see docs/FAB_ASSETS.md) ---
    if unreal.EditorAssetLibrary.does_directory_exist(TREE_ROOT):
        place_forest()
    else:
        log("Spruce Forest pack not found, skipping the forest")
    place_rocks()

    lvl_sub.save_current_level()
    log("level saved: %s" % LEVEL_PATH)


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
