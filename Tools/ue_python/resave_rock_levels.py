# Re-save the lake levels after the foliage types point at the new rock meshes (the level only picks up the new mesh when saved).
import unreal

def log(m):
    unreal.log("[resave_rocks] " + str(m))

lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for lvl in ["/Game/Lake/Lvl_Lake01", "/Game/Lake/Lvl_Lake02", "/Game/Lake/Lvl_Lake03", "/Game/Menu/Lvl_MainMenu"]:
    if not unreal.EditorAssetLibrary.does_asset_exist(lvl):
        log("skip " + lvl)
        continue
    lvl_sub.load_level(lvl)
    n = 0
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.InstancedFoliageActor):
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                m = c.get_editor_property("static_mesh")
                if m and "Rock" in m.get_name():
                    n += 1
                    log("%s %s inst=%d" % (lvl.split("/")[-1], m.get_name(), c.get_instance_count()))
    ok = lvl_sub.save_current_level()
    log("saved %s ok=%s rockComponents=%d" % (lvl, ok, n))
log("done")
