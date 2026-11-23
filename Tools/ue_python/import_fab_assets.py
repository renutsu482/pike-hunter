# Pike Hunter - imports the staged Megascans rocks and the Forest Floor textures (2K) and builds their materials.
# Run Tools\prepare_fab_textures.ps1 first. Idempotent (re-imports and rebuilds). Editor closed.
import unreal

STAGING = "D:/pike-hunter/PikeHunter/Saved/FabStaging"
ROCK_DIR = "/Game/Lake/Rocks"
GROUND_DIR = "/Game/Lake/Ground"
ROCKS = ["Granite_Rock", "Nordic_Forest_Cluster_Rock_Small", "Mossy_Rock_Formation"]
MAPS = ["BaseColor", "Normal", "Roughness", "AO"]


def log(msg):
    unreal.log("[fab_import] " + str(msg))


def run_import(filename, dest_path, dest_name, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", filename)
    task.set_editor_property("destination_path", dest_path)
    task.set_editor_property("destination_name", dest_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    if options is not None:
        task.set_editor_property("options", options)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    return list(paths)


def import_texture(folder, prefix, map_name, dest_dir):
    """Imports <prefix>_<map>.jpg as T_<prefix>_<map> with correct color/linear settings."""
    name = "T_%s_%s" % (prefix, map_name)
    run_import("%s/%s/%s_%s.jpg" % (STAGING, folder, prefix, map_name), dest_dir, name)
    path = "%s/%s" % (dest_dir, name)
    tex = unreal.EditorAssetLibrary.load_asset(path)
    if tex is None:
        raise RuntimeError("texture not imported: " + path)
    if map_name == "Normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif map_name in ("Roughness", "AO"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    unreal.EditorAssetLibrary.save_asset(path)
    return tex


def make_material(name, dest_dir, tex):
    path = "%s/%s" % (dest_dir, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, dest_dir, unreal.Material, unreal.MaterialFactoryNew())
    lib = unreal.MaterialEditingLibrary

    def sampler(map_name, y, sampler_type):
        n = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -600, y)
        n.set_editor_property("parameter_name", map_name)
        n.set_editor_property("texture", tex[map_name])
        n.set_editor_property("sampler_type", sampler_type)
        return n

    base = sampler("BaseColor", -300, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    nrm = sampler("Normal", 0, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rgh = sampler("Roughness", 300, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    ao = sampler("AO", 600, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    lib.connect_material_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    lib.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    lib.connect_material_property(rgh, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    lib.connect_material_property(ao, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    return mat


def import_rock(prefix):
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("automated_import_should_detect_type", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm_data = opts.get_editor_property("static_mesh_import_data")
    sm_data.set_editor_property("combine_meshes", True)
    sm_data.set_editor_property("auto_generate_collision", True)
    sm_data.set_editor_property("build_nanite", True)
    mesh_name = "SM_" + prefix
    run_import("%s/%s/%s.fbx" % (STAGING, prefix, prefix), ROCK_DIR, mesh_name, opts)
    mesh = unreal.EditorAssetLibrary.load_asset("%s/%s" % (ROCK_DIR, mesh_name))
    if mesh is None:
        raise RuntimeError("mesh not imported: " + prefix)
    tex = {m: import_texture(prefix, prefix, m, ROCK_DIR) for m in MAPS}
    mat = make_material("M_" + prefix, ROCK_DIR, tex)
    for i in range(len(mesh.get_editor_property("static_materials"))):
        mesh.set_material(i, mat)
    unreal.EditorAssetLibrary.save_asset("%s/%s" % (ROCK_DIR, mesh_name))
    ext = mesh.get_bounds().box_extent
    log("rock %s imported: %.0f x %.0f x %.0f cm, nanite=%s, material slots=%d" % (
        prefix, ext.x * 2, ext.y * 2, ext.z * 2,
        mesh.get_editor_property("nanite_settings").get_editor_property("enabled"),
        len(mesh.get_editor_property("static_materials"))))


def import_ground():
    for m in MAPS:
        import_texture("Forest_Floor", "Forest_Floor", m, GROUND_DIR)
    log("forest floor textures imported to %s" % GROUND_DIR)


def main():
    for d in (ROCK_DIR, GROUND_DIR):
        if not unreal.EditorAssetLibrary.does_directory_exist(d):
            unreal.EditorAssetLibrary.make_directory(d)
    for label, fn in [("forest floor", import_ground)] + [("rock " + r, (lambda r=r: import_rock(r))) for r in ROCKS]:
        try:
            fn()
            log("OK: " + label)
        except Exception as e:
            import traceback
            log("FAILED: %s -> %s" % (label, e))
            log(traceback.format_exc())


main()
