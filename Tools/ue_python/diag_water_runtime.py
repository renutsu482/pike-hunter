# Runs inside a normal (offscreen) editor session: waits some ticks, then dumps the Water plugin's runtime state to Saved/diag_water.txt and quits.
import unreal

state = {"n": 0}
out = []


def tick(dt):
    state["n"] += 1
    if state["n"] < 900:
        return
    unreal.unregister_slate_post_tick_callback(handle)
    try:
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        for a in eas.get_all_level_actors():
            lab = a.get_actor_label()
            if lab == "PikeWaterZone":
                tex = a.get_editor_property("water_info_texture_array")
                out.append("zone info texture array: %s" % tex)
                wm = a.get_editor_property("water_mesh")
                out.append("water mesh component: %s visible=%s bounds=%s" % (wm, wm.get_editor_property("visible"), wm.get_editor_property("hidden_in_game")))
                out.append("zone index: %s" % a.get_editor_property("water_zone_index"))
            if lab == "PikeWaterLake":
                comp = a.get_editor_property("water_body_component")
                out.append("body index: %s" % comp.get_editor_property("water_body_index"))
                out.append("body info mat: %s" % comp.get_water_info_material_instance())
                out.append("body mat inst: %s" % comp.get_water_material_instance())
                out.append("body actor tick/hidden: hidden=%s" % a.is_hidden_ed())
                try:
                    r = comp.get_water_surface_info_at_location(unreal.Vector(0.0, 9000.0, 100.0), True, True)
                    out.append("surface info at lake centre: %s" % (r,))
                except BaseException as e:
                    out.append("surface info ERR %s" % e)
    except BaseException as e:
        import traceback
        out.append("ERR %s %s" % (e, traceback.format_exc()))
    open("D:/pike-hunter/PikeHunter/Saved/diag_water.txt", "w").write("\n".join(out))
    unreal.SystemLibrary.quit_editor() if hasattr(unreal.SystemLibrary, "quit_editor") else unreal.SystemLibrary.execute_console_command(None, "QUIT_EDITOR")


handle = unreal.register_slate_post_tick_callback(tick)
