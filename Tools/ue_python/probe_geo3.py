import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[probe6] " + str(m))
targets = ["copy_mesh_to_static_mesh", "copy_mesh_from_static_mesh", "copy_mesh_to_asset", "set_static_mesh", "compute_uv_box", "set_mesh_uv", "auto_generate_xatlas", "compute_polygroup_uv", "recompute_uvs"]
found = {}
for n in dir(unreal):
    c = getattr(unreal, n, None)
    if not isinstance(c, type):
        continue
    for t in targets:
        if hasattr(c, t):
            found.setdefault(t, []).append(n)
for t in targets:
    log("%s -> %s" % (t, ", ".join(found.get(t, [])[:6]) or "NOT FOUND"))
f = getattr(unreal.StaticMesh, "copy_mesh_to_static_mesh", None) if False else None
# doc strings of the likely candidates
for cname in found.get("copy_mesh_to_static_mesh", [])[:1]:
    fn = getattr(getattr(unreal, cname), "copy_mesh_to_static_mesh")
    log("DOC %s.copy_mesh_to_static_mesh: %s" % (cname, (fn.__doc__ or "").replace("\n", " | ")[:700]))
for cname in found.get("compute_polygroup_uv", [])[:0]:
    pass
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe6.txt"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(lines))
