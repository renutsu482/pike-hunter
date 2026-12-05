# Probe: is GeometryScripting available in the commandlet (needed to recenter rock pivots)?
import unreal
names = [n for n in dir(unreal) if n.startswith("GeometryScriptLibrary_StaticMesh") or n.startswith("GeometryScriptLibrary_MeshTransform") or n.startswith("GeometryScriptLibrary_MeshBasics")]
unreal.log("[probe_geo] classes: " + str(names))
for c in names:
    cls = getattr(unreal, c)
    unreal.log("[probe_geo] %s: %s" % (c, [m for m in dir(cls) if not m.startswith("_") and ("copy" in m or "translate" in m or "bounds" in m or "transform" in m)][:30]))
