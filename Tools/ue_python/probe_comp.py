import unreal, os
lines = []
def log(m):
    lines.append(str(m)); unreal.log("[comp] " + str(m))
log("Actor comp fns: " + ", ".join(n for n in dir(unreal.Actor) if "component" in n.lower() and not n.startswith("_"))[:600])
log("HISM add fns: " + ", ".join(n for n in dir(unreal.HierarchicalInstancedStaticMeshComponent) if "instance" in n.lower() and not n.startswith("_"))[:600])
for cname in ["SubobjectDataSubsystem", "EditorActorSubsystem", "InstancedFoliageActor", "FoliageInstancedStaticMeshComponent"]:
    c = getattr(unreal, cname, None)
    log("%s: %s" % (cname, ", ".join(n for n in dir(c) if not n.startswith("_") and ("add" in n.lower() or "comp" in n.lower() or "instance" in n.lower()))[:400] if c else "MISSING"))
log("StaticMeshActor ctor props: " + ", ".join(n for n in dir(unreal.StaticMeshActor) if "root" in n or "scene" in n)[:300])
log("HISMActor: " + str(hasattr(unreal, "HierarchicalInstancedStaticMeshActor")) + " ISMActor: " + str(hasattr(unreal, "InstancedStaticMeshActor")))
with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_comp.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
