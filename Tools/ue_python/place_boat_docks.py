# Pike Hunter - places a wooden pier + ABoatDock actor on the south shore of each lake level (step 4.2).
# The dock's +X axis points at the lake (+Y world), BoatSpawn sits 400 cm out on the water, DisembarkPoint on the deck.
# Idempotent: removes the actors it created earlier (labels starting with "BoatDock" / "DockPier").
# Run with Tools\run_ue_python.ps1 (editor closed). Optional env var PIKE_LAKE = lake_01 | lake_02 | lake_03 (default: all).
import importlib.util
import math
import os
import unreal

BASE = "D:/pike-hunter/Tools/ue_python/"
LEVELS = {
    "lake_01": "/Game/Lake/Lvl_Lake01",
    "lake_02": "/Game/Lake/Lvl_Lake02",
    "lake_03": "/Game/Lake/Lvl_Lake03",
    "menu": "/Game/Menu/Lvl_MainMenu",      # copy of lake 1, same terrain
}
DECK_TOP = 35.0          # deck surface above the water (cm)
DECK_LEN = 420.0         # along the dock +X axis (from the shore side to the water side)
DECK_WIDTH = 230.0
DECK_BACK = 270.0        # how far the deck starts behind the dock root (towards the land)
WOOD = "/Game/Boats/M_Dock_Wood"   # weathered CC0 wood, world projected (upgrade_world_materials.py)


def log(m):
    unreal.log("[boat_docks] " + str(m))


def load_module(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def terrain_for(key):
    """Terrain generator module configured for the lake (same overrides as build_lake_variant.py)."""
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


def find_shore_y(terrain, x):
    """Walk from the player side towards the lake centre along x and return the first y where the ground is under water."""
    cx, cy = terrain.LAKE_CENTER
    y = cy - terrain.LAKE_RADII[1] * 1.6
    last_land = y
    while y < cy:
        z = terrain.height_and_color(x, y)[0]
        if z < terrain.WATER_Z - 25.0:
            return last_land
        last_land = y
        y += 25.0
    raise RuntimeError("no shore found")


def spawn_mesh(actor_sub, mesh_path, loc, scale, label, material):
    actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc))
    actor.set_actor_label(label)
    comp = actor.get_editor_property("static_mesh_component")
    comp.set_editor_property("static_mesh", unreal.EditorAssetLibrary.load_asset(mesh_path))
    actor.set_actor_scale3d(unreal.Vector(*scale))
    if material:
        comp.set_material(0, material)
    return actor


def place(key):
    path = LEVELS[key]
    terrain = terrain_for(key)
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not lvl_sub.load_level(path):
        raise RuntimeError("could not load " + path)
    for act in actor_sub.get_all_level_actors():
        lab = act.get_actor_label()
        if lab.startswith("BoatDock") or lab.startswith("DockPier"):
            actor_sub.destroy_actor(act)

    shore_y = find_shore_y(terrain, 0.0)
    water_z = terrain.WATER_Z
    deck_z = water_z + DECK_TOP
    log("%s: shore y = %.0f, water z = %.0f" % (key, shore_y, water_z))
    wood = unreal.EditorAssetLibrary.load_asset(WOOD)
    cube = "/Engine/BasicShapes/Cube"
    cyl = "/Engine/BasicShapes/Cylinder"

    # the dock actor: root at the shore line, deck top height; +X (yaw 90) points at the lake
    dock_cls = getattr(unreal, "BoatDock")
    dock = actor_sub.spawn_actor_from_class(dock_cls, unreal.Vector(0.0, shore_y, deck_z), unreal.Rotator(0.0, 0.0, 90.0))
    dock.set_actor_label("BoatDock")
    dock.get_editor_property("boat_spawn").set_relative_location(unreal.Vector(400.0, 0.0, 0.0), False, False)
    dock.get_editor_property("disembark_point").set_relative_location(unreal.Vector(-120.0, 0.0, 100.0), False, False)

    # --- deck: individual boards across the width (X), gaps between them, tiny height / length jitter like old boards ---
    import random
    rnd = random.Random(7 + len(key))
    plank_t = 5.0
    plank_w = 17.5
    gap = 1.3
    y0 = shore_y - DECK_BACK
    n_planks = int(DECK_LEN / (plank_w + gap))
    for i in range(n_planks):
        py = y0 + plank_w * 0.5 + i * (plank_w + gap)
        length = DECK_WIDTH + rnd.uniform(-3.0, 4.0)
        dz = rnd.uniform(-0.25, 0.25)
        spawn_mesh(actor_sub, cube, (rnd.uniform(-1.5, 1.5), py, deck_z - plank_t * 0.5 + dz),
                   (length / 100.0, plank_w / 100.0, plank_t / 100.0), "DockPier_Plank%d" % i, wood)
    # --- under-structure: 3 stringers along the pier, cross beams at both ends and the middle ---
    beam_h = 12.0
    for sx in (-DECK_WIDTH * 0.42, 0.0, DECK_WIDTH * 0.42):
        spawn_mesh(actor_sub, cube, (sx, shore_y + ((DECK_LEN - DECK_BACK) - DECK_BACK) / 2.0, deck_z - plank_t - beam_h * 0.5),
                   (0.09, (DECK_LEN - 10.0) / 100.0, beam_h / 100.0), "DockPier_Stringer", wood)
    for by in (y0 + 28.0, y0 + DECK_LEN * 0.5, y0 + DECK_LEN - 28.0):
        spawn_mesh(actor_sub, cube, (0.0, by, deck_z - plank_t - beam_h - 5.0),
                   ((DECK_WIDTH - 6.0) / 100.0, 0.10, 0.10), "DockPier_CrossBeam", wood)
    # --- posts: round piles, slight lean, reaching below the lake bed; the two at the water end stick up as mooring posts ---
    for sx in (-1.0, 1.0):
        for k, end_y in enumerate((y0 + 30.0, y0 + DECK_LEN * 0.5, y0 + DECK_LEN - 30.0)):
            top_extra = 55.0 if k == 2 else 0.0
            length = 300.0 + top_extra
            a = spawn_mesh(actor_sub, cyl, (sx * (DECK_WIDTH / 2.0 - 8.0), end_y, deck_z - plank_t - 150.0 + top_extra * 0.5),
                           (0.19, 0.19, length / 100.0), "DockPier_Post", wood)
            a.set_actor_rotation(unreal.Rotator(rnd.uniform(-1.2, 1.2), rnd.uniform(-1.2, 1.2), 0.0), False)
    # --- rope coil on each mooring post ---
    for sx in (-1.0, 1.0):
        spawn_mesh(actor_sub, cyl, (sx * (DECK_WIDTH / 2.0 - 8.0), y0 + DECK_LEN - 30.0, deck_z + 18.0), (0.24, 0.24, 0.07), "DockPier_Rope", wood)
    lvl_sub.save_current_level()
    log("%s: dock placed and level saved" % key)


def main():
    only = os.environ.get("PIKE_LAKE", "")
    keys = [only] if only else ["lake_01", "lake_02", "lake_03", "menu"]
    for k in keys:
        place(k)


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
