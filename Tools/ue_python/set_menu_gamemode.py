# Set Lvl_MainMenu WorldSettings GameMode Override to AMainMenuGameMode.
import unreal

MAP = "/Game/Menu/Lvl_MainMenu"
GM_PATH = "/Script/PikeHunter.MainMenuGameMode"


def log(m):
    unreal.log("[set_menu_gamemode] " + str(m))


def main():
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not lvl_sub.load_level(MAP):
        raise RuntimeError("load failed " + MAP)
    world = unreal.EditorLevelLibrary.get_editor_world()
    ws = world.get_world_settings()
    gm_cls = unreal.load_class(None, GM_PATH)
    if gm_cls is None:
        # Soft class path form
        gm_cls = unreal.EditorAssetLibrary.load_blueprint_class(GM_PATH)
    if gm_cls is None:
        raise RuntimeError("could not load class " + GM_PATH)
    ws.set_editor_property("default_game_mode", gm_cls)
    # Also clear any BP override if present as game_mode_override-like fields
    try:
        ws.set_editor_property("default_game_mode", gm_cls)
    except Exception as e:
        log("set default_game_mode warn: %s" % e)
    lvl_sub.save_current_level()
    log("WorldSettings.default_game_mode -> %s" % gm_cls)
    log("DONE")


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
