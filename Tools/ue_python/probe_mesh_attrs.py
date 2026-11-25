# Probe: DynamicMesh methods about material IDs, vertex colors, normals, transforms (used by fishing asset builders).
import unreal

mesh = unreal.DynamicMesh()
names = [n for n in dir(mesh) if not n.startswith("_") and n.islower()]
for key in ("material", "color", "polygroup", "transform", "translate", "scale", "rotate", "append_cylinder", "append_sphere", "append_cone", "revolve", "sweep", "bend", "triangle_material", "attribute"):
    sel = [n for n in names if key in n]
    unreal.log("[probe_attrs] '%s': %s" % (key, ", ".join(sel)))
unreal.log("[probe_attrs] options classes: " + ", ".join(n for n in dir(unreal) if n.startswith("GeometryScriptPrimitiveOptions") or n.startswith("GeometryScriptCopyMesh") or "VertexColor" in n))
