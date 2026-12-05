# Probe: which foliage / actors stand within 250 cm of the point (1900, 3775) on lake_03 (what stopped the rock-climb test short)?
import unreal

lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
lvl_sub.load_level("/Game/Lake/Lvl_Lake03")
P = unreal.Vector(1900.0, 3775.0, 0.0)
R = 250.0


def log(m):
    unreal.log("[probe_rock] " + str(m))


for a in eas.get_all_level_actors():
    cls = a.get_class().get_name()
    if "InstancedFoliage" in cls:
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            mesh = c.get_editor_property("static_mesh")
            n = c.get_instance_count()
            for i in range(n):
                t = c.get_instance_transform(i, True)
                loc = t.translation
                d = ((loc.x - P.x) ** 2 + (loc.y - P.y) ** 2) ** 0.5
                if d < R:
                    log("foliage %s inst %d at (%.0f,%.0f,%.0f) dist %.0f scale %.2f" % (mesh.get_name() if mesh else None, i, loc.x, loc.y, loc.z, d, t.scale3d.x))
    else:
        loc = a.get_actor_location()
        d = ((loc.x - P.x) ** 2 + (loc.y - P.y) ** 2) ** 0.5
        if d < R * 2:
            log("actor %s (%s) at (%.0f,%.0f,%.0f) dist %.0f" % (a.get_actor_label(), cls, loc.x, loc.y, loc.z, d))
