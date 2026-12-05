# Probe: can the commandlet import a Poly Haven glTF (CC0) into /Game/Lake/RealRocks? Prints created assets + bounds.
# Source folder is passed with env var PH_DIR (folder holding <id>/<id>_2k.gltf). Idempotent (replace existing).
import os
import unreal

PH_DIR = os.environ.get("PH_DIR", "")
IDS = os.environ.get("PH_IDS", "rock_moss_set_01").split(",")
DEST = "/Game/Lake/RealRocks"


def log(m):
    unreal.log("[probe_gltf] " + str(m))


for pid in IDS:
    src = os.path.join(PH_DIR, pid, pid + "_2k.gltf").replace("\\", "/")
    if not os.path.exists(src):
        log("missing " + src)
        continue
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", DEST + "/" + pid)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    except Exception as e:
        log("import FAILED %s: %s" % (pid, e))
        continue
    paths = task.get_editor_property("imported_object_paths")
    log("%s imported: %s" % (pid, list(paths)))
    for p in unreal.EditorAssetLibrary.list_assets(DEST + "/" + pid, recursive=True):
        a = unreal.EditorAssetLibrary.load_asset(p)
        extra = ""
        if isinstance(a, unreal.StaticMesh):
            b = a.get_bounds()
            extra = " bounds ext=(%.0f,%.0f,%.0f) tris=%d mats=%d" % (
                b.box_extent.x, b.box_extent.y, b.box_extent.z,
                a.get_num_triangles(0) if hasattr(a, "get_num_triangles") else -1,
                len(a.static_materials))
        log("  asset " + p + " (" + a.get_class().get_name() + ")" + extra)
log("done")
