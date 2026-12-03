import unreal
out = []
lvl = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
lvl.load_level("/Game/Lake/Lvl_Lake01")
for a in eas.get_all_level_actors():
    lab = a.get_actor_label()
    if lab in ("PikeWaterZone", "PikeWaterLake", "LakeWater", "LakeTerrain"):
        out.append("== %s (%s) loc %s" % (lab, a.get_class().get_name(), a.get_actor_location()))
        if lab == "PikeWaterZone":
            for p in ("zone_extent", "render_target_resolution", "water_mesh", "b_auto_include_landscapes_as_terrain", "overlap_priority", "water_info_texture_array"):
                try:
                    out.append("  %s = %s" % (p, a.get_editor_property(p)))
                except BaseException as e:
                    out.append("  %s ERR %s" % (p, e))
            wm = a.get_editor_property("water_mesh")
            for p in ("far_distance_material", "far_distance_mesh_extent", "tile_size", "extent_in_tiles", "tessellation_factor", "lod_scale"):
                try:
                    out.append("  mesh.%s = %s" % (p, wm.get_editor_property(p)))
                except BaseException as e:
                    out.append("  mesh.%s ERR" % p)
        if lab == "PikeWaterLake":
            comp = a.get_editor_property("water_body_component")
            out.append("  comp %s" % comp)
            for p in ("water_material", "water_mesh_override", "water_zone_override", "target_wave_mask_depth", "shape_dilation", "mobility", "water_waves", "affects_landscape"):
                try:
                    out.append("  %s = %s" % (p, comp.get_editor_property(p)))
                except BaseException as e:
                    out.append("  %s ERR %s" % (p, e))
            sp = a.get_editor_property("spline_comp")
            out.append("  spline points %d closed %s length %s" % (sp.get_number_of_spline_points(), sp.is_closed_loop(), sp.get_spline_length()))
            out.append("  p0 %s p10 %s" % (sp.get_location_at_spline_point(0, unreal.SplineCoordinateSpace.WORLD), sp.get_location_at_spline_point(10, unreal.SplineCoordinateSpace.WORLD)))
            out.append("  comp bounds %s" % (comp.bounds,) if hasattr(comp, "bounds") else "")
open("D:/pike-hunter/PikeHunter/Saved/probe_water_level.txt", "w").write("\n".join(out))
