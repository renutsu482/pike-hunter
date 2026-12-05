# Pike Hunter - rock collision fix (Recep 2026-12-05: "can't climb rocks, invisible block when close").
# Rock foliage used the render mesh as collision (complex-as-simple): jagged triangles snag the capsule and steep facets block step-up.
# Replace with a few convex hulls (smooth, walkable tops) and mark the foliage body so characters may step on it.
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import unreal

ROCK_FT = ["FT_SM_Granite_Rock", "FT_SM_Nordic_Forest_Cluster_Rock_Small", "FT_SM_Mossy_Rock_Formation"]
HULLS = 6
MAX_VERTS = 24
PRECISION = 100000


def log(m):
    unreal.log("[rock_collision] " + str(m))


sm_sub = unreal.EditorStaticMeshLibrary
for name in ROCK_FT:
    path = "/Game/Lake/Foliage/" + name
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        log("missing " + path)
        continue
    ft = unreal.EditorAssetLibrary.load_asset(path)
    mesh = ft.get_editor_property("mesh")
    if not mesh:
        log("no mesh on " + name)
        continue
    try:
        sm_sub.remove_collisions(mesh)
        ok = sm_sub.set_convex_decomposition_collisions(mesh, HULLS, MAX_VERTS, PRECISION)
        log("%s convex decomposition ok=%s" % (name, ok))
        body = mesh.get_editor_property("body_setup")
        if body:
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AND_COMPLEX)
            log("%s hulls now: %s" % (name, len(body.get_editor_property("agg_geom").get_editor_property("convex_elems"))))
        unreal.EditorAssetLibrary.save_asset(mesh.get_path_name())
    except Exception as e:
        log("FAILED on %s: %s" % (name, e))
    bi = ft.get_editor_property("body_instance")
    bi.set_editor_property("collision_enabled", unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    bi.set_editor_property("collision_profile_name", "BlockAll")
    ft.set_editor_property("body_instance", bi)
    unreal.EditorAssetLibrary.save_asset(path)
log("done")
