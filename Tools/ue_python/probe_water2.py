# Pike Hunter - probe 2: Water plugin properties + content paths. Output goes to Saved/probe_water2.txt (read it with the Read tool).
import unreal

OUT = []


def w(m):
    OUT.append(str(m))


unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Water/Materials", "/Water/Materials/WaterSurface"], True)
assets = unreal.EditorAssetLibrary.list_assets("/Water/Materials/WaterSurface", recursive=True, include_folder=False)
w("assets under /Water/Materials/WaterSurface: %d" % len(assets))
for a in assets:
    w("  " + a)
for a in unreal.EditorAssetLibrary.list_assets("/Water/Materials/PostProcessing", recursive=True, include_folder=False):
    w("  " + a)

for cls_name in ("WaterBodyLakeComponent", "WaterZone", "WaterBodyLake", "WaterSplineComponent", "WaterMeshComponent"):
    cls = getattr(unreal, cls_name)
    cdo = unreal.get_default_object(cls)
    props = []
    for p in dir(cdo):
        if p.startswith("_"):
            continue
        try:
            v = getattr(cdo, p)
        except Exception:
            continue
        if callable(v):
            continue
        props.append(p)
    w("== %s props: %s" % (cls_name, props))
    methods = []
    for m in dir(cdo):
        if m.startswith("_"):
            continue
        try:
            if callable(getattr(cdo, m)):
                methods.append(m)
        except BaseException:
            pass
    w("== %s methods: %s" % (cls_name, [m for m in methods if any(k in m for k in ("water", "spline", "zone", "material", "extent", "update", "rebuild", "set_", "get_"))][:80]))

import os
path = "D:/pike-hunter/PikeHunter/Saved/probe_water2.txt"
with open(path, "w", encoding="utf-8") as f:
    f.write("\n".join(OUT))
unreal.log("[probe_water2] wrote " + path)
