# Remap IA_Interact: remove B, ensure E + Gamepad_Special_Left (step 15.2).
import unreal

IMC_PATH = "/Game/Input/IMC_Default"
ACTION_PATH = "/Game/Input/Actions/IA_Interact"


def log(m):
    unreal.log("[remap_interact_e] " + str(m))


def main():
    imc = unreal.EditorAssetLibrary.load_asset(IMC_PATH)
    action = unreal.EditorAssetLibrary.load_asset(ACTION_PATH)
    if not imc or not action:
        log("FAIL missing IMC or IA_Interact")
        return
    imc.modify(True)
    imc.unmap_all_keys_from_action(action)

    for kname in ("E", "Gamepad_Special_Left"):
        key = unreal.Key()
        key.set_editor_property("key_name", kname)
        imc.map_key(action, key)
        log("mapped IA_Interact -> %s" % kname)

    unreal.EditorAssetLibrary.save_asset(IMC_PATH)
    log("OK")


if __name__ == "__main__":
    main()
