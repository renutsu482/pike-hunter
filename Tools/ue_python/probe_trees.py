# Pike Hunter - lists static meshes of the Spruce Forest pack (name, size, materials, nanite) so we can pick trees.
import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[trees] " + str(m))
reg = unreal.AssetRegistryHelpers.get_asset_registry()
assets = reg.get_assets_by_path("/Game/PN_interactiveSpruceForest/Meshes", recursive=True)
sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
log("assets under Meshes: %d" % len(assets))
for a in sorted(assets, key=lambda x: str(x.package_path) + str(x.asset_name)):
    if str(a.asset_class_path.asset_name) != "StaticMesh":
        continue
    m = a.get_asset()
    ext = m.get_bounds().box_extent
    try:
        tris = sm_sub.get_number_verts(m, 0)
    except Exception:
        tris = -1
    mats = [str(s.material_slot_name) for s in m.get_editor_property("static_materials")]
    nanite = m.get_editor_property("nanite_settings").get_editor_property("enabled")
    log("%s | %s | size(cm) %.0fx%.0fx%.0f | verts LOD0 %s | nanite %s | mats %s" % (a.package_path, a.asset_name, ext.x*2, ext.y*2, ext.z*2, tris, nanite, ",".join(mats)))
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_trees.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
