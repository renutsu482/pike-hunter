# Lists every key mapping of IMC_Default (action -> key) so the controls can be written down for the player.
import unreal

imc = unreal.EditorAssetLibrary.load_asset("/Game/Input/IMC_Default")
rows = {}
for m in imc.get_editor_property("default_key_mappings").get_editor_property("mappings"):
    a = m.get_editor_property("action")
    k = str(m.get_editor_property("key").get_editor_property("key_name"))
    rows.setdefault(a.get_name() if a else "?", []).append(k)
for name in sorted(rows):
    unreal.log("[list_keys] %s: %s" % (name, ", ".join(rows[name])))
