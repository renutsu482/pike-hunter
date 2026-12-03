# Pike Hunter - tunes /Game/Lake/MI_LakeWater (instance of the Water plugin's lake material) for a Nordic forest lake: dark teal-green, soft shore edge.
# Idempotent, cheap (no shader recompile for instance parameters). Run with Tools\run_ue_python.ps1 (editor closed). Edit the dicts below and re-run to iterate.
import unreal

PATH = "/Game/Lake/MI_LakeWater"

SCALARS = {
    "Water Opacity Mask Offset": -3.0,        # plugin default -24 hides the first 24 cm of depth: the shoreline sat metres away from the dock
    "Default Near Normal Strength": 0.32,
    "Default Distant Normal Strength": 0.30,
    "Water Roughness": 0.03,
    "Foam Distance": 140.0,                   # narrow shore foam
    "Foam Opacity": 0.75,
}
VECTORS = {
    "Water Albedo": (0.30, 0.42, 0.34, 0.5),
    "Scattering": (0.35, 0.55, 0.48, 0.5),
    "Absorption": (38.0, 85.0, 120.0, 8.0),
}


def log(m):
    unreal.log("[tune_water] " + str(m))


def info(name):
    pi = unreal.MaterialParameterInfo()
    pi.set_editor_property("name", name)
    return pi


unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous(["/Water/Materials"], True)
mi = unreal.EditorAssetLibrary.load_asset(PATH)
if mi is None:
    raise RuntimeError("run build_water_bodies.py first (MI_LakeWater missing)")
sv = []
for k, v in SCALARS.items():
    e = unreal.ScalarParameterValue()
    e.set_editor_property("parameter_info", info(k))
    e.set_editor_property("parameter_value", float(v))
    sv.append(e)
vv = []
for k, v in VECTORS.items():
    e = unreal.VectorParameterValue()
    e.set_editor_property("parameter_info", info(k))
    e.set_editor_property("parameter_value", unreal.LinearColor(*v))
    vv.append(e)
mi.set_editor_property("scalar_parameter_values", sv)
mi.set_editor_property("vector_parameter_values", vv)
unreal.MaterialEditingLibrary.update_material_instance(mi)
unreal.EditorAssetLibrary.save_asset(PATH)
log("saved with %d scalar and %d vector overrides" % (len(sv), len(vv)))
