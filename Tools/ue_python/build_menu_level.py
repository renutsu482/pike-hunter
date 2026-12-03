# Pike Hunter - builds /Game/Menu/Lvl_MainMenu: a copy of the first lake used as the animated background of the main menu / lobby.
# Keeps terrain, water, sky, fog, forest and the pier; removes the PlayerStart and the invisible wading wall; adds a CameraActor "MenuCamera"
# (the menu code moves it slowly) positioned on the shore looking over the water towards the dock at golden hour.
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import unreal

SRC = "/Game/Lake/Lvl_Lake01"
DST_DIR = "/Game/Menu"
DST = DST_DIR + "/Lvl_MainMenu"


def log(m):
    unreal.log("[menu_level] " + str(m))


def main():
    if not unreal.EditorAssetLibrary.does_directory_exist(DST_DIR):
        unreal.EditorAssetLibrary.make_directory(DST_DIR)
    if unreal.EditorAssetLibrary.does_asset_exist(DST):
        unreal.EditorAssetLibrary.delete_asset(DST)
    if not unreal.EditorAssetLibrary.duplicate_asset(SRC, DST):
        raise RuntimeError("could not duplicate " + SRC)
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not lvl_sub.load_level(DST):
        raise RuntimeError("could not load " + DST)
    removed = 0
    dock_loc = None
    for a in eas.get_all_level_actors():
        lab = a.get_actor_label()
        if lab in ("PlayerStart", "LakeBarrier"):
            eas.destroy_actor(a)
            removed += 1
        elif lab == "BoatDock":
            dock_loc = a.get_actor_location()
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == "MenuCamera":
            eas.destroy_actor(a)
    # camera: on the sand, low, looking over the water at the pier (the dock root is at the shore line)
    d = dock_loc or unreal.Vector(0.0, 4000.0, -10.0)
    loc = unreal.Vector(d.x - 380.0, d.y - 520.0, d.z + 140.0)
    cam = eas.spawn_actor_from_class(unreal.CameraActor, loc, unreal.Rotator(0.0, -4.0, 62.0))
    cam.set_actor_label("MenuCamera")
    comp = cam.get_editor_property("camera_component")
    comp.set_editor_property("field_of_view", 62.0)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    ws = world.get_world_settings()
    gm_cls = unreal.load_class(None, "/Script/PikeHunter.MainMenuGameMode")
    if gm_cls is None:
        raise RuntimeError("MainMenuGameMode class missing")
    ws.set_editor_property("default_game_mode", gm_cls)
    lvl_sub.save_current_level()
    log("main menu level saved (removed %d actors, camera at %s, gamemode=%s)" % (removed, loc, gm_cls))


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
