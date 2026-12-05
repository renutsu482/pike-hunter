# Probe: material overrides on rock foliage types and on the level ISM components (why the new rock materials do not show).
import unreal

def log(m):
    unreal.log("[probe_ovr] " + str(m))

for n in ["FT_SM_Granite_Rock", "FT_SM_Mossy_Rock_Formation", "FT_SM_Nordic_Forest_Cluster_Rock_Small"]:
    ft = unreal.EditorAssetLibrary.load_asset("/Game/Lake/Foliage/" + n)
    log("%s mesh=%s overrides=%s" % (n, ft.get_editor_property("mesh").get_path_name(), [m.get_path_name() if m else None for m in ft.get_editor_property("override_materials")]))
    mesh = ft.get_editor_property("mesh")
    log("   mesh slots=%s" % [ (s.material_interface.get_path_name() if s.material_interface else None) for s in mesh.static_materials])
lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
lvl_sub.load_level("/Game/Lake/Lvl_Lake01")
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in eas.get_all_level_actors():
    if isinstance(a, unreal.InstancedFoliageActor):
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            m = c.get_editor_property("static_mesh")
            if m and "Rock" in m.get_name():
                log("comp mesh=%s mats=%s" % (m.get_name(), [x.get_path_name() if x else None for x in c.get_materials()]))
