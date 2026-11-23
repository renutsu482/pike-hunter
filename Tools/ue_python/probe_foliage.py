import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[fol] " + str(m))
f = unreal.InstancedFoliageActor.add_instances
log("add_instances doc: " + (f.__doc__ or "").replace("\n", " | ")[:600])
for n in ("get_instanced_foliage_actor_for_current_level", "get_instanced_foliage_actor_for_level"):
    fn = getattr(unreal.InstancedFoliageActor, n, None)
    log("%s: %s" % (n, (fn.__doc__ or "").replace("\n", " | ")[:300] if fn else "MISSING"))
log("InstancedFoliageActor statics: " + ", ".join(n for n in dir(unreal.InstancedFoliageActor) if ("foliage" in n.lower() or "type" in n.lower() or "instance" in n.lower()) and not n.startswith("_"))[:600])
log("FoliageType_ISM props: " + ", ".join(n for n in dir(unreal.FoliageType_InstancedStaticMesh) if not n.startswith("_") and n.islower() and ("mesh" in n or "cull" in n or "collision" in n or "shadow" in n or "scal" in n or "align" in n or "random" in n or "density" in n))[:700])
log("factory: " + str(hasattr(unreal, "FoliageType_InstancedStaticMeshFactory")))
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_fol.txt"), "w", encoding="utf-8") as fh:
    fh.write("\n".join(lines))
