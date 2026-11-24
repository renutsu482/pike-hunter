import unreal
t = unreal.AutomationEditorTask
unreal.log("[probe_shots] task: " + ", ".join(m for m in dir(t) if not m.startswith("_")))
unreal.log("[probe_shots] tick: " + str([m for m in dir(unreal) if "tick_callback" in m]))
unreal.log("[probe_shots] quit: " + str([m for m in dir(unreal.SystemLibrary) if "quit" in m]))
c = unreal.CameraComponent
unreal.log("[probe_shots] cam: " + str([p for p in ("constrain_aspect_ratio", "aspect_ratio", "field_of_view") if p in dir(c)]))
