# Pike Hunter - makes the Sun (DirectionalLight) and SkyLight Movable in Lvl_Lake01 so the time-of-day system can rotate / dim them at runtime.
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import unreal

LEVEL_PATH = "/Game/Lake/Lvl_Lake01"


def log(m):
    unreal.log("[set_lighting_movable] " + str(m))


def main():
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not lvl_sub.load_level(LEVEL_PATH):
        raise RuntimeError("could not load " + LEVEL_PATH)
    changed = 0
    for act in actor_sub.get_all_level_actors():
        label = act.get_actor_label()
        if label in ("Sun", "SkyLight"):
            comp = act.get_editor_property("light_component")
            before = comp.get_editor_property("mobility")
            if before != unreal.ComponentMobility.MOVABLE:
                comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
                changed += 1
            log("%s mobility %s -> %s" % (label, before, comp.get_editor_property("mobility")))
    if changed:
        lvl_sub.save_current_level()
        log("level saved (%d components changed)" % changed)
    else:
        log("nothing to change")


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
