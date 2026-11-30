# Pike Hunter - world collision fixes (Recep's play test, 2026-11-30):
#   1. rocks are foliage instances created with no collision -> the player walked through them. Give the rock foliage types a blocking profile.
#   2. the player could walk down into the lake and under the water -> add an INVISIBLE wall along the wading contour of each lake
#      (ground = water level - WADE_DEPTH). It only blocks the Pawn channel (lures, line traces, boats and the camera ignore it) and has a
#      gap at the pier so the player can still walk onto the dock.
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed). Optional env var PIKE_LAKE = lake_01 | lake_02 | lake_03 (default all).
import importlib.util
import math
import os
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"
LEVELS = {"lake_01": "/Game/Lake/Lvl_Lake01", "lake_02": "/Game/Lake/Lvl_Lake02", "lake_03": "/Game/Lake/Lvl_Lake03"}
WADE_DEPTH = 45.0           # the player may stand in water up to this deep (cm); capsule half height is 96
WALL_BOTTOM = -250.0        # relative to the water level
WALL_TOP = 450.0
RAYS = 240
DOCK_GAP_HALF_X = 380.0     # no wall within this X distance of the pier (x = 0) ...
DOCK_GAP_Y = 900.0          # ... and this far (Y) either side of the shore at the pier
ROCK_FT = ["FT_SM_Granite_Rock", "FT_SM_Nordic_Forest_Cluster_Rock_Small", "FT_SM_Mossy_Rock_Formation"]
MESH_DIR = "/Game/Lake/Walls"


def log(m):
    unreal.log("[world_collision] " + str(m))


def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def terrain_for(key):
    mod = load_module("terrain_" + key, BASE + "build_lake_assets.py")
    if key != "lake_01":
        cfg = load_module("lake_configs_" + key, BASE + "lake_configs.py").VARIANTS[key]
        mod.HALF_SIZE = cfg["half_size"]
        mod.CELLS = cfg["cells"]
        mod.LAKE_CENTER = cfg["center"]
        mod.LAKE_RADII = cfg["radii"]
        mod.LAKE_DEPTH = cfg["depth"]
        mod.HILL_HEIGHT = cfg["hills"]
    return mod


def fix_rocks():
    for name in ROCK_FT:
        path = "/Game/Lake/Foliage/" + name
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            log("missing " + path)
            continue
        ft = unreal.EditorAssetLibrary.load_asset(path)
        mesh = ft.get_editor_property("mesh")
        body = mesh.get_editor_property("body_setup") if mesh else None
        if body:
            log("%s mesh collision trace flag %s, agg geom: %s" % (name, body.get_editor_property("collision_trace_flag"), body.get_editor_property("agg_geom")))
            if "USE_COMPLEX" not in str(body.get_editor_property("collision_trace_flag")):
                body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)   # rocks have no simple hulls: use the render mesh
                unreal.EditorAssetLibrary.save_asset(mesh.get_path_name())
        bi = ft.get_editor_property("body_instance")
        bi.set_editor_property("collision_enabled", unreal.CollisionEnabled.QUERY_AND_PHYSICS)
        try:
            bi.set_collision_profile_name("BlockAll")
        except Exception as e:
            log("set_collision_profile_name failed: %s" % e)
        ft.set_editor_property("body_instance", bi)
        unreal.EditorAssetLibrary.save_asset(path)
        log("rock foliage type %s now blocks" % name)


def find_contour(terrain, angle_deg):
    a = math.radians(angle_deg)
    cx, cy = terrain.LAKE_CENTER
    target = terrain.WATER_Z - WADE_DEPTH
    lo, hi = 0.0, max(terrain.LAKE_RADII) * 2.5        # inside (ground below target) .. outside (above)
    for _ in range(40):
        mid = (lo + hi) / 2.0
        z = terrain.height_and_color(cx + math.cos(a) * mid, cy + math.sin(a) * mid)[0]
        if z < target:
            lo = mid
        else:
            hi = mid
    return cx + math.cos(a) * lo, cy + math.sin(a) * lo


def build_wall_mesh(terrain, shore_y):
    verts, tris, pts = [], [], []
    for i in range(RAYS):
        pts.append(find_contour(terrain, 360.0 * i / RAYS))
    z0 = terrain.WATER_Z + WALL_BOTTOM
    z1 = terrain.WATER_Z + WALL_TOP
    ok = []
    for i in range(RAYS):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % RAYS]
        mx, my = (x0 + x1) / 2.0, (y0 + y1) / 2.0
        gap = abs(mx) < DOCK_GAP_HALF_X and abs(my - shore_y) < DOCK_GAP_Y
        ok.append(not gap)
    for i in range(RAYS):
        if not ok[i]:
            continue
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % RAYS]
        b = len(verts)
        verts += [unreal.Vector(x0, y0, z0), unreal.Vector(x1, y1, z0), unreal.Vector(x1, y1, z1), unreal.Vector(x0, y0, z1)]
        tris += [unreal.IntVector(b, b + 1, b + 2), unreal.IntVector(b, b + 2, b + 3), unreal.IntVector(b, b + 2, b + 1), unreal.IntVector(b, b + 3, b + 2)]   # both faces
    lists = unreal.GeometryScript_List
    mesh = unreal.DynamicMesh()
    mesh.add_vertices_to_mesh(lists.convert_array_to_vector_list(verts))
    mesh.add_triangles_to_mesh(lists.convert_array_to_triangle_list(tris))
    log("wall: %d segments, %d gap segments" % (sum(ok), RAYS - sum(ok)))
    return mesh


def make_mesh_asset(mesh, name):
    if not unreal.EditorAssetLibrary.does_directory_exist(MESH_DIR):
        unreal.EditorAssetLibrary.make_directory(MESH_DIR)
    path = "%s/%s" % (MESH_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    sm = unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/Plane", path)
    opts = unreal.GeometryScriptCopyMeshToAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", False)
    enum_cls = unreal.GeometryScriptGenerateLightmapUVOptions
    off = [m for m in dir(enum_cls) if m.isupper() and "DO_NOT" in m]
    if off:
        opts.set_editor_property("generate_lightmap_u_vs", getattr(enum_cls, off[0]))
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, sm, opts, unreal.GeometryScriptMeshWriteLOD(False, 0))
    body = sm.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    unreal.EditorAssetLibrary.save_asset(path)
    return sm


def place_wall(key):
    terrain = terrain_for(key)
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not lvl_sub.load_level(LEVELS[key]):
        raise RuntimeError("could not load " + LEVELS[key])
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == "LakeBarrier":
            eas.destroy_actor(a)
    shore_y = None
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == "BoatDock":
            shore_y = a.get_actor_location().y
    if shore_y is None:
        shore_y = terrain.LAKE_CENTER[1] - terrain.LAKE_RADII[1]
        log("no BoatDock found, gap placed at the south shore")
    sm = make_mesh_asset(build_wall_mesh(terrain, shore_y), "SM_LakeBarrier_" + key)
    actor = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0.0, 0.0, 0.0))
    actor.set_actor_label("LakeBarrier")
    comp = actor.get_editor_property("static_mesh_component")
    comp.set_editor_property("static_mesh", sm)
    comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    comp.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
    comp.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
    comp.set_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN, unreal.CollisionResponseType.ECR_BLOCK)
    comp.set_cast_shadow(False)
    actor.set_actor_hidden_in_game(True)
    lvl_sub.save_current_level()
    log("%s: invisible wading barrier placed and level saved" % key)


def main():
    fix_rocks()
    only = os.environ.get("PIKE_LAKE", "")
    for k in ([only] if only else ["lake_01", "lake_02", "lake_03"]):
        place_wall(k)


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
