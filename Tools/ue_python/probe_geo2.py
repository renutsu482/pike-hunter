import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[probe5] " + str(m))
names = sorted(n for n in dir(unreal.DynamicMesh) if not n.startswith("_") and n.islower())
log("count=%d" % len(names))
keys = ["copy", "static", "normal", "uv", "color", "subdiv", "grid", "rect", "material", "vertex_pos", "triangle", "buffers", "new_", "get_num", "vertex_count", "tri_count", "set_vertex", "set_all"]
for k in keys:
    log("%s: %s" % (k, ", ".join(n for n in names if k in n)))
# signature hints for the two key calls
for fn in ["add_vertices_to_mesh", "add_triangles_to_mesh", "append_buffers_to_mesh", "copy_mesh_to_static_mesh"]:
    f = getattr(unreal.DynamicMesh, fn, None)
    log("%s doc: %s" % (fn, (f.__doc__ or "").replace("\n", " | ")[:500] if f else "MISSING"))
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe5.txt"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(lines))
