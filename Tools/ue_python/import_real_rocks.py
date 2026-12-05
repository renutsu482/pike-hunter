# Pike Hunter - replace the procedural/Fab-pack rock meshes with real photoscanned CC0 rocks (Poly Haven).
# Source glTF folders are expected in env PH_DIR (<id>/<id>_2k.gltf + .bin + textures/). Poly Haven "set" glTFs lay the rocks out with node
# translations; we zero them so every mesh has its pivot at its own centre (foliage instances then sit where the old rock sat).
# Result: FT_SM_Granite_Rock / FT_SM_Mossy_Rock_Formation / FT_SM_Nordic_Forest_Cluster_Rock_Small point at the new meshes (names kept via
# "_Real" copies so GameMode proxy matching (Contains("SM_Granite_Rock") etc.) keeps working). Idempotent. Editor closed.
import json
import os
import shutil
import tempfile
import unreal

PH_DIR = os.environ.get("PH_DIR", "")
DEST = "/Game/Lake/RealRocks"
# (source id, mesh asset name inside the import, target copy name in /Game/Lake/Rocks, foliage type to repoint)
MAP = [
    ("boulder_01", "boulder_01_2k", "SM_Granite_Rock_Real", "FT_SM_Granite_Rock"),
    ("rock_moss_set_01", "rock_moss_set_01_rock01", "SM_Mossy_Rock_Formation_Real", "FT_SM_Mossy_Rock_Formation"),
    ("rock_moss_set_01", "rock_moss_set_01_rock03", "SM_Nordic_Forest_Cluster_Rock_Small_Real", "FT_SM_Nordic_Forest_Cluster_Rock_Small"),
]


def log(m):
    unreal.log("[real_rocks] " + str(m))


def centred_copy(pid):
    """Copy the glTF folder to a temp dir with node translations zeroed."""
    src = os.path.join(PH_DIR, pid)
    tmp = os.path.join(tempfile.gettempdir(), "pike_rocks_" + pid)
    if os.path.exists(tmp):
        shutil.rmtree(tmp)
    shutil.copytree(src, tmp)
    gl = os.path.join(tmp, pid + "_2k.gltf")
    with open(gl, "r", encoding="utf-8") as f:
        g = json.load(f)
    for n in g.get("nodes", []):
        if "translation" in n:
            n["translation"] = [0.0, 0.0, 0.0]
    with open(gl, "w", encoding="utf-8") as f:
        json.dump(g, f)
    return gl.replace("\\", "/")


imported = set()
for pid, mesh_name, copy_name, ft_name in MAP:
    base = "%s/%s/%s_2k/StaticMeshes/%s" % (DEST, pid, pid, mesh_name)
    if pid not in imported:
        gl = centred_copy(pid)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", gl)
        task.set_editor_property("destination_path", DEST + "/" + pid)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        imported.add(pid)
        log("imported " + pid)
    mesh = unreal.EditorAssetLibrary.load_asset(base)
    if not mesh:
        log("MISSING mesh " + base)
        continue
    b = mesh.get_bounds()
    log("%s origin=(%.0f,%.0f,%.0f) ext=(%.0f,%.0f,%.0f)" % (mesh_name, b.origin.x, b.origin.y, b.origin.z, b.box_extent.x, b.box_extent.y, b.box_extent.z))
    target = "/Game/Lake/Rocks/" + copy_name
    if unreal.EditorAssetLibrary.does_asset_exist(target):
        unreal.EditorAssetLibrary.delete_asset(target)
    unreal.EditorAssetLibrary.duplicate_asset(base, target)
    new_mesh = unreal.EditorAssetLibrary.load_asset(target)
    ft = unreal.EditorAssetLibrary.load_asset("/Game/Lake/Foliage/" + ft_name)
    if not ft:
        log("MISSING foliage type " + ft_name)
        continue
    ft.set_editor_property("mesh", new_mesh)
    ft.set_editor_property("cast_shadow", True)
    unreal.EditorAssetLibrary.save_asset("/Game/Lake/Foliage/" + ft_name)
    unreal.EditorAssetLibrary.save_asset(target)
    log("%s -> %s" % (ft_name, target))
log("done")
