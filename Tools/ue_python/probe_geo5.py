import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[probe8] " + str(m))
found = {}
for n in dir(unreal):
    c = getattr(unreal, n, None)
    if not isinstance(c, type): continue
    for m in dir(c):
        ml = m.lower()
        if ("vector_list" in ml or "triangle_list" in ml or "color_list" in ml or "index_list" in ml) and ("make" in ml or "from" in ml or "convert" in ml or "array" in ml):
            found.setdefault(n, []).append(m)
for k, v in sorted(found.items()):
    log("%s: %s" % (k, ", ".join(sorted(set(v))[:12])))
log("VectorList props: " + ", ".join(m for m in dir(unreal.GeometryScriptVectorList) if not m.startswith("_") and m.islower())[:500])
log("TriangleList props: " + ", ".join(m for m in dir(unreal.GeometryScriptTriangleList) if not m.startswith("_") and m.islower())[:500])
log("ColorList props: " + ", ".join(m for m in dir(unreal.GeometryScriptColorList) if not m.startswith("_") and m.islower())[:500])
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe8.txt"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(lines))
