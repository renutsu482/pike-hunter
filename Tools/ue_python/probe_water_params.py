import unreal
lib = unreal.MaterialEditingLibrary
unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Water/Materials"], True)
out = []
mi = unreal.EditorAssetLibrary.load_asset("/Water/Materials/WaterSurface/Water_Material_Lake")
out.append("Lake MI parent: %s" % mi.get_editor_property("parent").get_path_name())
cur = mi
chain = []
while isinstance(cur, unreal.MaterialInstance):
    chain.append(cur.get_path_name())
    cur = cur.get_editor_property("parent")
out.append("chain: %s -> base %s" % (chain, cur.get_path_name()))
for kind, fn_names, getter in (("scalar", "get_scalar_parameter_names", "get_material_instance_scalar_parameter_value"),
                               ("vector", "get_vector_parameter_names", "get_material_instance_vector_parameter_value"),
                               ("texture", "get_texture_parameter_names", None),
                               ("static_switch", "get_static_switch_parameter_names", None)):
    try:
        names = getattr(lib, fn_names)(mi)
    except BaseException as e:
        out.append("%s ERR %s" % (kind, e))
        continue
    out.append("== %s (%d)" % (kind, len(names)))
    for n in names:
        v = ""
        if getter:
            try:
                v = getattr(lib, getter)(mi, n)
            except BaseException:
                v = "?"
        out.append("  %s = %s" % (n, v))
open("D:/pike-hunter/PikeHunter/Saved/probe_water_params.txt", "w").write("\n".join(out))
