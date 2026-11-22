# Unreal Python scripts

Editor scripting for asset/level work, so we do not click through the editor UI.

- Plugins enabled in `PikeHunter.uproject` (Editor target only): `PythonScriptPlugin` (Beta), `EditorScriptingUtilities` (Beta).
- Run (editor CLOSED): `powershell -File Tools\run_ue_python.ps1 -Script Tools\ue_python\<script>.py`
- Under the hood: `UnrealEditor-Cmd.exe <uproject> -run=PythonScript -Script=<file>` (verified in the engine source, `PythonScriptCommandlet.cpp`).
- Scripts must be idempotent where possible (safe to run twice) and must save what they change (`unreal.EditorAssetLibrary.save_asset`).
- Always commit before running a script that creates or edits assets, so `git restore` can undo it.

Scripts:
- `probe.py`, `probe_lake.py`: check engine version and which Python APIs exist in UE 5.8.
