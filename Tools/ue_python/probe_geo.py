# Pike Hunter - probe 4: real GeometryScript library class names and the methods we need.
import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[probe4] " + str(m))

libs = sorted(n for n in dir(unreal) if n.startswith("GeometryScript") and ("Library" in n or "Function" in n))
log("lib classes (%d): %s" % (len(libs), ", ".join(libs)))
want = ["add_vert", "add_tri", "append_subdiv", "append_grid", "copy_mesh_to_static", "recompute_normals", "set_vertex_pos",
        "set_mesh_uv", "set_num_uv", "set_all_mesh_material", "set_vertex_color", "compute_uv", "new_static", "get_vertex_count",
        "append_box", "append_rect", "set_mesh_vertex_positions", "get_all_vertex_pos", "create_new_dynamic", "set_vertex_uv"]
for ln in libs:
    c = getattr(unreal, ln)
    names = [n for n in dir(c) if not n.startswith("_") and n.islower()]
    hits = [n for n in names if any(w in n for w in want)]
    if hits:
        log("%s -> %s" % (ln, ", ".join(hits)))
log("DynamicMesh methods: %s" % ", ".join(n for n in dir(unreal.DynamicMesh) if not n.startswith("_") and n.islower())[:300])
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
log("EditorActorSubsystem spawn fns: %s" % ", ".join(n for n in dir(sub) if "spawn" in n))
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe4.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
