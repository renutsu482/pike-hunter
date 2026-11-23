# Probe: which Enhanced Input classes/methods exist in the 5.8 python API, and how existing assets look.
import unreal


def log(m):
    unreal.log("[probe_input] " + str(m))


log("InputAction: %s" % hasattr(unreal, "InputAction"))
log("InputMappingContext: %s" % hasattr(unreal, "InputMappingContext"))
log("factories with 'Input' or 'DataAsset': %s" % [n for n in dir(unreal) if n.endswith("Factory") and ("Input" in n or "DataAsset" in n)])
log("InputMappingContext methods: %s" % [n for n in dir(unreal.InputMappingContext) if not n.startswith("_") and ("map" in n.lower() or "key" in n.lower() or "mapping" in n.lower())])
log("InputAction props: %s" % [n for n in dir(unreal.InputAction) if not n.startswith("_") and n.islower()][:40])
log("Keys: %s" % [n for n in dir(unreal.Key) if False])
for path in ("/Game/Input/Actions/IA_Cast", "/Game/Input/Actions/IA_Reel", "/Game/Input/IMC_Default"):
    a = unreal.EditorAssetLibrary.load_asset(path)
    log("%s -> %s" % (path, a))
imc = unreal.EditorAssetLibrary.load_asset("/Game/Input/IMC_Default")
if imc:
    for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings"):
        log("mapping: action=%s key=%s" % (m.get_editor_property("action"), m.get_editor_property("key").get_editor_property("key_name")))
bp = unreal.EditorAssetLibrary.load_asset("/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter")
log("BP char: %s" % bp)
if bp:
    cdo = unreal.get_default_object(bp.generated_class())
    log("cdo: %s" % cdo)
    for p in ("cast_action", "reel_action", "drag_up_action", "drag_down_action"):
        try:
            log("%s = %s" % (p, cdo.get_editor_property(p)))
        except Exception as e:
            log("%s ERR %s" % (p, e))
    fc = cdo.get_editor_property("fishing_component")
    log("fishing_component: %s" % fc)
