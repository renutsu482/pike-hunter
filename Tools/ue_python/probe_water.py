# Pike Hunter - probe: which Water plugin classes / properties does UE 5.8 Python expose? (run with Tools\run_ue_python.ps1)
import unreal


def log(m):
    unreal.log("[probe_water] " + str(m))


names = [n for n in dir(unreal) if "Water" in n]
log("Water-related names: %d" % len(names))
for n in sorted(names):
    log("  " + n)

for cls_name in ("WaterBodyLake", "WaterZone", "WaterBodyComponent", "WaterBodyLakeComponent", "WaterSubsystem", "WaterBodyActor"):
    cls = getattr(unreal, cls_name, None)
    log("%s -> %s" % (cls_name, cls))
    if cls is None:
        continue
    try:
        cdo = unreal.get_default_object(cls)
        props = [p for p in dir(cdo) if not p.startswith("_") and not callable(getattr(cdo, p, None))]
        log("  props: %s" % props)
    except Exception as e:
        log("  props ERR %s" % e)

for path in ("/Water/Materials/WaterSurface/Water_Material_Lake", "/Water/Materials/WaterSurface/Water_Material_Inst",
             "/Water/Materials/WaterSurface/LODs/Water_Material_Lake_LOD", "/Water/Materials/PostProcessing/M_UnderWater_PostProcess_Volume",
             "/Water/Materials/WaterSurface/Water_Material_Ocean"):
    a = unreal.EditorAssetLibrary.load_asset(path)
    log("%s -> %s" % (path, a))
    if a is not None and isinstance(a, unreal.Material):
        try:
            log("  shading model %s blend %s" % (a.get_editor_property("shading_model"), a.get_editor_property("blend_mode")))
        except Exception as e:
            log("  ERR %s" % e)
