# Probe: which StaticMeshActors have bounds containing the rock-test blocking points (lake_01 near player-start side, lake_03 (1900,3775))?
import unreal

lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(m):
    unreal.log("[probe_rock] " + str(m))


for lvl, pts in (("/Game/Lake/Lvl_Lake03", [(1900.0, 3775.0)]), ("/Game/Lake/Lvl_Lake01", [(-2000.0, 1500.0)])):
    lvl_sub.load_level(lvl)
    for a in eas.get_all_level_actors():
        if not isinstance(a, unreal.StaticMeshActor):
            continue
        org, ext = a.get_actor_bounds(False)
        for (px, py) in pts:
            if abs(px - org.x) <= ext.x and abs(py - org.y) <= ext.y:
                comp = a.get_component_by_class(unreal.StaticMeshComponent)
                mesh = comp.get_editor_property("static_mesh") if comp else None
                log("%s pt(%.0f,%.0f): %s label=%s mesh=%s loc=(%.0f,%.0f,%.0f) ctr=(%.0f,%.0f,%.0f) ext=(%.0f,%.0f,%.0f) profile=%s" % (
                    lvl.split("/")[-1], px, py, a.get_name(), a.get_actor_label(), mesh.get_path_name() if mesh else None,
                    a.get_actor_location().x, a.get_actor_location().y, a.get_actor_location().z, org.x, org.y, org.z, ext.x, ext.y, ext.z,
                    comp.get_collision_profile_name() if comp else None))
