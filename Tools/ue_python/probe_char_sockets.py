# Probe: sockets / bones of the skeletal meshes used by BP_FirstPersonCharacter (rod attach points).
import unreal

BP_PATH = "/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter"
bp = unreal.EditorAssetLibrary.load_asset(BP_PATH)
cdo = unreal.get_default_object(bp.generated_class())
for label, getter in (("FirstPersonMesh", "first_person_mesh"), ("Mesh", "mesh")):
    try:
        comp = cdo.get_editor_property(getter)
    except Exception as e:
        unreal.log("[probe_sock] %s: no property (%s)" % (label, e))
        continue
    try:
        names = [str(n) for n in comp.get_all_socket_names()]
        unreal.log("[probe_sock] %s sockets/bones (%d): %s" % (label, len(names), [n for n in names if any(k in n.lower() for k in ("hand", "head", "grip", "weapon", "socket", "r_"))][:40]))
    except Exception as e:
        unreal.log("[probe_sock] %s get_all_socket_names failed: %s" % (label, e))
    unreal.log("[probe_sock] %s relative location %s rotation %s scale %s" % (label, comp.get_editor_property("relative_location"), comp.get_editor_property("relative_rotation"), comp.get_editor_property("relative_scale3d")))
