# Probe: bounds/triangles of the current rock meshes and foliage instance counts per FT in each lake level.
import unreal

def log(m):
    unreal.log("[probe_bounds] " + str(m))

for n in ["SM_Granite_Rock", "SM_Nordic_Forest_Cluster_Rock_Small", "SM_Mossy_Rock_Formation"]:
    m = unreal.EditorAssetLibrary.load_asset("/Game/Lake/Rocks/" + n)
    b = m.get_bounds()
    log("%s ext=(%.0f,%.0f,%.0f) mats=%d" % (n, b.box_extent.x, b.box_extent.y, b.box_extent.z, len(m.static_materials)))
lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
for lvl in ["Lvl_Lake01", "Lvl_Lake02", "Lvl_Lake03", "Lvl_Lake04"]:
    path = "/Game/Lake/" + lvl
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        continue
    lvl_sub.load_level(path)
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.InstancedFoliageActor):
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                mesh = c.get_editor_property("static_mesh")
                nm = mesh.get_name() if mesh else "?"
                if "Rock" in nm:
                    log("%s %s inst=%d" % (lvl, nm, c.get_instance_count()))
