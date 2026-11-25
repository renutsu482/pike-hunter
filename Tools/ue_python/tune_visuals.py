# Pike Hunter - tuning helper for the rod / cap attach transforms and a temporary look-down pitch for screenshots.
# Env vars (all optional):
#   PIKE_PITCH         PlayerStart pitch in degrees for Lvl_Lake01 (saved! restore with PIKE_PITCH=0 afterwards)
#   PIKE_ROD_FP        "x,y,z,pitch,yaw,roll"  -> BP_FirstPersonCharacter rod_fp_location / rod_fp_rotation
#   PIKE_ROD_TP        same for the third person rod
#   PIKE_CAP           same for the cap
# Run with Tools\run_ue_python.ps1 (editor closed).
import os
import unreal

BP_PATH = "/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter"
LEVEL = "/Game/Lake/Lvl_Lake01"


def log(m):
    unreal.log("[tune_visuals] " + str(m))


def parse(s):
    v = [float(x) for x in s.split(",")]
    return unreal.Vector(v[0], v[1], v[2]), unreal.Rotator(roll=v[5], pitch=v[3], yaw=v[4])


def main():
    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    cdo = unreal.get_default_object(bp.generated_class())
    changed = False
    for env, loc_prop, rot_prop in (("PIKE_ROD_FP", "rod_fp_location", "rod_fp_rotation"), ("PIKE_ROD_TP", "rod_tp_location", "rod_tp_rotation"), ("PIKE_CAP", "cap_location", "cap_rotation")):
        s = os.environ.get(env)
        if s:
            loc, rot = parse(s)
            cdo.modify(True)
            cdo.set_editor_property(loc_prop, loc)
            cdo.set_editor_property(rot_prop, rot)
            log("%s = %s / %s" % (env, loc, rot))
            changed = True
    if changed:
        unreal.EditorAssetLibrary.save_asset(BP_PATH)
        log("BP saved")
    pitch = os.environ.get("PIKE_PITCH")
    if pitch is not None:
        lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        lvl_sub.load_level(LEVEL)
        for a in eas.get_all_level_actors():
            if a.get_actor_label() == "PlayerStart":
                r = a.get_actor_rotation()
                a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=float(pitch), yaw=r.yaw), False)
                log("PlayerStart pitch -> %s" % pitch)
        lvl_sub.save_current_level()


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
