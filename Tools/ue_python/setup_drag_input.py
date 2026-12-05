# Pike Hunter - creates IA_DragUp / IA_DragDown, maps them in IMC_Default and assigns them on BP_FirstPersonCharacter.
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed). Keys: drag up = E / mouse wheel up / D-pad up,
# drag down = Q / mouse wheel down / D-pad down.
import unreal

ACTION_DIR = "/Game/Input/Actions"
IMC_PATH = "/Game/Input/IMC_Default"
BP_PATH = "/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter"
ACTIONS = {
    "IA_DragUp": ("drag_up_action", ["E", "MouseScrollUp", "Gamepad_DPad_Up"]),
    "IA_DragDown": ("drag_down_action", ["Q", "MouseScrollDown", "Gamepad_DPad_Down"]),
    # catch screen (step 1.6)
    "IA_SellFish": ("sell_fish_action", ["F", "Gamepad_FaceButton_Top"]),
    "IA_TrophyFish": ("trophy_fish_action", ["T", "Gamepad_FaceButton_Left"]),
    "IA_ReleaseFish": ("release_fish_action", ["G", "Gamepad_FaceButton_Right"]),
    # inventory menu (step 2.3). While the menu is open the character ignores move/look/fishing input.
    "IA_Inventory": ("inventory_action", ["Tab", "Gamepad_Special_Right"]),
    "IA_MenuUp": ("menu_up_action", ["Up", "Gamepad_DPad_Up"]),
    "IA_MenuDown": ("menu_down_action", ["Down", "Gamepad_DPad_Down"]),
    "IA_MenuLeft": ("menu_left_action", ["Left", "Gamepad_DPad_Left"]),
    "IA_MenuRight": ("menu_right_action", ["Right", "Gamepad_DPad_Right"]),
    "IA_MenuConfirm": ("menu_confirm_action", ["Enter", "Gamepad_FaceButton_Bottom"]),
    "IA_MenuBack": ("menu_back_action", ["BackSpace", "Gamepad_FaceButton_Right"]),
    # inventory / shop page switch (step 2.4)
    "IA_MenuPagePrev": ("menu_page_prev_action", ["Q", "Gamepad_LeftShoulder"]),
    "IA_MenuPageNext": ("menu_page_next_action", ["E", "Gamepad_RightShoulder"]),
    # boats (step 15.2): board / leave at dock — E / Back (B was conflicting with UX copy; menu uses E only while open).
    "IA_Interact": ("interact_action", ["E", "Gamepad_Special_Left"]),
    # modern fishing controls (step 7.1): hold left mouse = reel, hold right mouse = pay out line
    "IA_Reel": ("reel_action", ["R", "LeftMouseButton", "Gamepad_RightTrigger"]),
    "IA_LineOut": ("line_out_action", ["RightMouseButton", "Gamepad_LeftTrigger"]),
}
OBSOLETE = ["IA_KeepFish"]      # renamed to IA_SellFish in step 2.1


def log(m):
    unreal.log("[setup_drag_input] " + str(m))


def get_or_create_action(name):
    path = "%s/%s" % (ACTION_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    asset = tools.create_asset(name, ACTION_DIR, unreal.InputAction, unreal.InputAction_Factory())
    unreal.EditorAssetLibrary.save_asset(path)
    log("created %s" % path)
    return asset


def main():
    imc = unreal.EditorAssetLibrary.load_asset(IMC_PATH)
    imc.modify(True)     # mark the package dirty, otherwise save_asset silently skips it
    existing = set()
    for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings"):
        a = m.get_editor_property("action")
        existing.add((a.get_name() if a else "", str(m.get_editor_property("key").get_editor_property("key_name"))))

    for old in OBSOLETE:
        old_path = "%s/%s" % (ACTION_DIR, old)
        if unreal.EditorAssetLibrary.does_asset_exist(old_path):
            imc.unmap_all_keys_from_action(unreal.EditorAssetLibrary.load_asset(old_path))
            unreal.EditorAssetLibrary.delete_asset(old_path)
            log("removed obsolete %s and its mappings" % old)

    actions = {}
    for name, (prop, keys) in ACTIONS.items():
        action = get_or_create_action(name)
        actions[name] = action
        for k in keys:
            if (name, k) in existing:
                log("mapping %s -> %s already there" % (name, k))
                continue
            key = unreal.Key()
            key.set_editor_property("key_name", k)
            imc.map_key(action, key)
            log("mapped %s -> %s" % (name, k))
    unreal.EditorAssetLibrary.save_asset(IMC_PATH)

    bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.modify(True)
    for name, (prop, keys) in ACTIONS.items():
        cdo.set_editor_property(prop, actions[name])
        log("BP %s = %s" % (prop, cdo.get_editor_property(prop).get_name()))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_asset(BP_PATH)
    log("done")


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
