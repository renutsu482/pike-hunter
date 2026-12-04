# Pike Hunter - realistic casting range for DA_BasicRod (Recep: "the lure does not travel far enough").
# Lake 1 is 140 m x 110 m, a real spinning rod casts 30-60 m. Range = v^2 * sin(2*pitch) / g (g = 980 cm/s^2), pitch = aim + CastPitchOffset.
#   MaxCastSpeed 3800 cm/s at 24 deg -> ~6.4 km/s^2 ... ~66 m, MinCastSpeed 1100 -> ~5.5 m (a soft lob).
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import unreal

PATH = "/Game/Fishing/DA_BasicRod"
VALUES = {
    "min_cast_speed": 1100.0,
    "max_cast_speed": 3800.0,
    "cast_pitch_offset_degrees": 12.0,
    "max_lure_flight_time_seconds": 7.5,
    "max_line_length_cm": 10000.0,
}


def log(m):
    unreal.log("[tune_rod] " + str(m))


da = unreal.EditorAssetLibrary.load_asset(PATH)
if da is None:
    raise RuntimeError("DA_BasicRod not found at " + PATH)
for k, v in VALUES.items():
    old = da.get_editor_property(k)
    da.set_editor_property(k, v)
    log("%s: %s -> %s" % (k, old, da.get_editor_property(k)))
unreal.EditorAssetLibrary.save_asset(PATH)
log("saved")
