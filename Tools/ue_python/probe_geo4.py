import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[probe7] " + str(m))
cls = unreal.GeometryScript_AssetUtils
names = sorted(n for n in dir(cls) if not n.startswith("_") and n.islower())
log("AssetUtils: " + ", ".join(names))
for fn in ["copy_mesh_to_static_mesh", "create_new_static_mesh_asset_from_mesh", "create_new_static_mesh_asset"]:
    f = getattr(cls, fn, None)
    if f: log("DOC %s: %s" % (fn, (f.__doc__ or "").replace("\n", " | ")[:500]))
log("CopyMeshToAssetOptions props: " + ", ".join(n for n in dir(unreal.GeometryScriptCopyMeshToAssetOptions) if not n.startswith("_") and n.islower())[:500])
# can we construct a DynamicMesh?
try:
    m = unreal.DynamicMesh()
    log("DynamicMesh() ok: " + str(m))
except Exception as e:
    log("DynamicMesh() ERR: %s" % e)
    try:
        m = unreal.new_object(unreal.DynamicMesh)
        log("new_object ok: " + str(m))
    except Exception as e2:
        log("new_object ERR: %s" % e2)
log("MaterialProperty names: " + ", ".join(n for n in dir(unreal.MaterialProperty) if n.startswith("MP_BASE") or n.startswith("MP_ROUGH") or n.startswith("MP_NORMAL") or n.startswith("MP_OPAC") or n.startswith("MP_SPEC") or n.startswith("MP_EMISS"))[:400])
log("MaterialShadingModel water: " + ", ".join(n for n in dir(unreal.MaterialShadingModel) if "WATER" in n or "LIT" in n)[:300])
log("SLW output props: " + ", ".join(n for n in dir(unreal.MaterialExpressionSingleLayerWaterMaterialOutput) if not n.startswith("_") and n.islower())[:700])
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe7.txt"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(lines))
