# Probe: parent material + parameters of the imported rock material instances (why do the rocks render near-black?).
import unreal

def log(m):
    unreal.log("[probe_mat] " + str(m))

for p in ["/Game/Lake/RealRocks/boulder_01/boulder_01_2k/Materials/boulder_01", "/Game/Lake/RealRocks/rock_moss_set_01/rock_moss_set_01_2k/Materials/rock_moss_set_01"]:
    mi = unreal.EditorAssetLibrary.load_asset(p)
    log("%s parent=%s" % (p.split("/")[-1], mi.get_editor_property("parent").get_path_name() if mi.get_editor_property("parent") else None))
    lib = unreal.MaterialEditingLibrary
    for kind, names in (("tex", lib.get_texture_parameter_names(mi)), ("vec", lib.get_vector_parameter_names(mi)), ("scalar", lib.get_scalar_parameter_names(mi)), ("static", [])):
        for n in names:
            if kind == "tex":
                v = lib.get_material_instance_texture_parameter_value(mi, n)
                log("  tex %s = %s" % (n, v.get_path_name() if v else None))
            elif kind == "vec":
                log("  vec %s = %s" % (n, lib.get_material_instance_vector_parameter_value(mi, n)))
            else:
                log("  scalar %s = %s" % (n, lib.get_material_instance_scalar_parameter_value(mi, n)))
    tex = unreal.EditorAssetLibrary.load_asset(p.replace("Materials/", "Textures/") .rsplit("/", 1)[0] + "/" + p.split("/")[-1] + "_diff")
    if tex:
        log("  diffuse tex srgb=%s compression=%s" % (tex.get_editor_property("srgb"), tex.get_editor_property("compression_settings")))
