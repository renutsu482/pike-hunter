import unreal
out = []
lvl = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
lvl.load_level("/Game/Lake/Lvl_Lake01")
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
out.append("subsystem methods: %s" % [m for m in dir(unreal.WaterSubsystem) if not m.startswith("_")])
try:
    sub = unreal.WaterSubsystem.get_water_subsystem(world)
    out.append("sub = %s" % sub)
    out.append("rendering enabled: %s" % sub.is_water_rendering_enabled())
    out.append("water time: %s" % sub.get_water_time_seconds())
    out.append("shallow water enabled: %s" % sub.is_shallow_water_simulation_enabled())
except BaseException as e:
    out.append("sub ERR %s" % e)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in eas.get_all_level_actors():
    if a.get_actor_label() == "PikeWaterLake":
        comp = a.get_editor_property("water_body_component")
        out.append("body methods: %s" % [m for m in dir(comp) if "water" in m.lower() or "zone" in m.lower() or "mesh" in m.lower()][:60])
        try:
            out.append("zone: %s" % comp.get_water_zone())
        except BaseException as e:
            out.append("zone ERR %s" % e)
        try:
            out.append("surface z at loc: %s" % comp.get_water_surface_info_closest_to_world_location(unreal.Vector(0, 9000, 0), 0, False))
        except BaseException as e:
            out.append("info ERR %s" % e)
open("D:/pike-hunter/PikeHunter/Saved/probe_water_sub.txt", "w").write("\n".join(out))
