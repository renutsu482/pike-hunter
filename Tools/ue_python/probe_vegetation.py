import unreal
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Lake/Lvl_Lake01")
out = []
for a in eas.get_all_level_actors():
    if a.get_class().get_name() == "InstancedFoliageActor":
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            sm = c.get_editor_property("static_mesh")
            n = c.get_instance_count()
            nm = sm.get_name() if sm else None
            if nm and nm.startswith("SM_Veg_"):
                t = c.get_instance_transform(0, True) if n else None
                mats = [str(c.get_material(i)) for i in range(c.get_num_materials())]
                out.append("%s n=%d first=%s cull=%s/%s mat=%s vis=%s" % (nm, n, t.translation if t else None, c.get_editor_property("instance_start_cull_distance"), c.get_editor_property("instance_end_cull_distance"), mats, c.is_visible()))
for l in out:
    unreal.log("[probe_veg] " + l)
unreal.log("[probe_veg] done %d" % len(out))
