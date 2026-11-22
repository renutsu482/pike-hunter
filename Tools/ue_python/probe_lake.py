# Pike Hunter - Python probe 2: which landscape / water / geometry / foliage APIs exist.
import unreal, os

keys = ["Landscape", "SingleLayerWater", "GeometryScript", "Foliage", "ProceduralFoliage", "HeightFog", "SkyAtmosphere",
        "VolumetricCloud", "DirectionalLight", "PostProcessVolume", "StaticMeshEditorSubsystem", "MeshDescription",
        "ExponentialHeightFog", "SkyLight"]
names = dir(unreal)
lines = []
for k in keys:
    hits = sorted(n for n in names if k.lower() in n.lower())
    lines.append("%s (%d): %s" % (k, len(hits), ", ".join(hits[:25])))
out = os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe_lake.txt")
with open(out, "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
for l in lines:
    unreal.log("[probe2] " + l[:400])
