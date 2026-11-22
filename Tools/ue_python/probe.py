# Pike Hunter - Python probe: checks that editor scripting works and which APIs exist in UE 5.8.
import unreal

out_lines = []
def log(msg):
    out_lines.append(str(msg))
    unreal.log("[probe] " + str(msg))

log("Engine version: " + unreal.SystemLibrary.get_engine_version())
log("Project dir: " + unreal.SystemLibrary.get_project_directory())

# Assets we created earlier.
reg = unreal.AssetRegistryHelpers.get_asset_registry()
assets = reg.get_assets_by_path("/Game/Fishing", recursive=True)
log("Assets under /Game/Fishing: " + ", ".join(sorted(str(a.asset_name) for a in assets)))

# Which authoring APIs exist in this engine version?
wanted = [
    "EditorAssetLibrary", "EditorAssetSubsystem", "EditorLevelLibrary", "EditorActorSubsystem",
    "LevelEditorSubsystem", "AssetToolsHelpers", "MaterialEditingLibrary", "MaterialFactoryNew",
    "BlueprintFactory", "BlueprintEditorLibrary", "DataAssetFactory", "InputActionFactory",
    "LandscapeEditorUtils", "MaterialInstanceConstantFactoryNew", "WorldFactory", "EditorLoadingAndSavingUtils",
]
for name in wanted:
    log("unreal.%s: %s" % (name, "OK" if hasattr(unreal, name) else "MISSING"))

import os
out_path = os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe.txt")
with open(out_path, "w", encoding="utf-8") as f:
    f.write("\n".join(out_lines))
log("Wrote " + out_path)
