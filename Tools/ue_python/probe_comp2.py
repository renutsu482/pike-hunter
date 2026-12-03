import unreal
out = []
cdo = unreal.get_default_object(unreal.StaticMeshActor)
out.append("actor comp methods: %s" % [m for m in dir(cdo) if "component" in m.lower()])
out.append("subobject subsystem: %s" % [m for m in dir(unreal.SubobjectDataSubsystem) if not m.startswith("_")][:60])
out.append("Water names with Terrain/Actor: %s" % [n for n in dir(unreal) if n.startswith("Water") and ("Terr" in n or "Actor" in n)])
open("D:/pike-hunter/PikeHunter/Saved/probe_comp2.txt", "w").write("\n".join(out))
