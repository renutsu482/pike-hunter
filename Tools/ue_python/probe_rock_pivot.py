# Probe: pivot offset (bounds origin relative to mesh pivot) of old vs new rock meshes.
import unreal

def log(m):
    unreal.log("[probe_pivot] " + str(m))

base = "/Game/Lake/RealRocks/"
paths = ["/Game/Lake/Rocks/SM_Granite_Rock", "/Game/Lake/Rocks/SM_Nordic_Forest_Cluster_Rock_Small", "/Game/Lake/Rocks/SM_Mossy_Rock_Formation",
         base + "boulder_01/boulder_01_2k/StaticMeshes/boulder_01_2k"]
for i in (1, 3, 6):
    paths.append(base + "rock_moss_set_01/rock_moss_set_01_2k/StaticMeshes/rock_moss_set_01_rock0%d" % i)
for p in paths:
    m = unreal.EditorAssetLibrary.load_asset(p)
    b = m.get_bounds()
    log("%s origin=(%.0f,%.0f,%.0f) ext=(%.0f,%.0f,%.0f) bottomZ=%.0f" % (p.split("/")[-1], b.origin.x, b.origin.y, b.origin.z, b.box_extent.x, b.box_extent.y, b.box_extent.z, b.origin.z - b.box_extent.z))
