# Pike Hunter - simple PBR rock master material + instances for the real (Poly Haven) rocks.
# Why: the Interchange glTF default material (MI_Default_Opaque_DS) rendered the rocks near-black in game.
# Master: BaseColor (sRGB) / Normal / Roughness(R) texture params, no extras (cheap, foliage-instancing safe). Idempotent. Editor closed.
import unreal

MAT_DIR = "/Game/Lake/RealRocks"
MASTER = MAT_DIR + "/M_RealRock"
SETS = {
    "boulder_01": ("/Game/Lake/RealRocks/boulder_01/boulder_01_2k/Textures/boulder_01_", ["SM_Granite_Rock_Real"]),
    "rock_moss_set_01": ("/Game/Lake/RealRocks/rock_moss_set_01/rock_moss_set_01_2k/Textures/rock_moss_set_01_",
                         ["SM_Mossy_Rock_Formation_Real", "SM_Nordic_Forest_Cluster_Rock_Small_Real"]),
}
lib = unreal.MaterialEditingLibrary


def log(m):
    unreal.log("[rock_mat] " + str(m))


def tex_param(mat, name, x, y, sampler=None, default_tex=None):
    node = lib.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", name)
    if default_tex:
        node.set_editor_property("texture", unreal.EditorAssetLibrary.load_asset(default_tex))
    if sampler is not None:
        node.set_editor_property("sampler_type", sampler)
    return node


def build_master():
    if unreal.EditorAssetLibrary.does_asset_exist(MASTER):
        unreal.EditorAssetLibrary.delete_asset(MASTER)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_RealRock", MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    T = "/Game/Lake/RealRocks/boulder_01/boulder_01_2k/Textures/boulder_01_"
    base = tex_param(mat, "BaseColor", -600, -200, None, T + "diff")
    nrm = tex_param(mat, "Normal", -600, 100, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, T + "nor_gl")
    rgh = tex_param(mat, "Rough", -600, 400, unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR, T + "rough")
    ok1 = lib.connect_material_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    ok2 = lib.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    ok3 = lib.connect_material_property(rgh, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    log("connect base=%s normal=%s rough=%s" % (ok1, ok2, ok3))
    if not ok1:
        ok1 = lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
        log("retry base with empty output name -> %s" % ok1)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_nanite", True)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(MASTER)
    log("master built")
    return mat


master = build_master()
for pid, (tex_prefix, meshes) in SETS.items():
    name = "MI_Rock_" + pid
    path = MAT_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", master)
    for param, suffix in (("BaseColor", "diff"), ("Normal", "nor_gl"), ("Rough", "rough")):
        t = unreal.EditorAssetLibrary.load_asset(tex_prefix + suffix)
        if not t:
            log("MISSING texture " + tex_prefix + suffix)
            continue
        if param == "Rough":
            t.set_editor_property("srgb", False)
            unreal.EditorAssetLibrary.save_asset(tex_prefix + suffix)
        if param == "Normal":
            t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            t.set_editor_property("srgb", False)
            unreal.EditorAssetLibrary.save_asset(tex_prefix + suffix)
        lib.set_material_instance_texture_parameter_value(mi, param, t)
    unreal.EditorAssetLibrary.save_asset(path)
    for mesh_name in meshes:
        mp = "/Game/Lake/Rocks/" + mesh_name
        mesh = unreal.EditorAssetLibrary.load_asset(mp)
        if not mesh:
            log("MISSING mesh " + mp)
            continue
        mesh.set_material(0, mi)
        unreal.EditorAssetLibrary.save_asset(mp)
        log("%s -> %s" % (mesh_name, name))
log("done")
