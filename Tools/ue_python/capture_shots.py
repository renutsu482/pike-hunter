# Pike Hunter - takes 1080x1920 (9:16) screenshots of Lvl_Lake01 from many camera angles for the devlog reels.
# Runs INSIDE the normal editor window (rendering needs the GPU), started by Tools/capture_devlog_shots.ps1:
#   UnrealEditor.exe PikeHunter.uproject /Game/Lake/Lvl_Lake01 -ExecutePythonScript=<this file>
# It spawns temporary cameras/lure and moves the sun, but NEVER saves the level (the editor quits without saving).
import importlib.util
import math
import unreal

RES_X, RES_Y = 1080, 1920
WARMUP_TICKS = 25         # ticks to let sky light / exposure settle after moving things
PREFIX = "devlog_"

_spec = importlib.util.spec_from_file_location("build_lake_assets", "D:/pike-hunter/Tools/ue_python/build_lake_assets.py")
terrain = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(terrain)
CX, CY = terrain.LAKE_CENTER


def log(msg):
    unreal.log("[capture_shots] " + str(msg))


def ground_z(x, y):
    z, _ = terrain.height_and_color(x, y)
    return max(z, terrain.WATER_Z)


def shore_point(angle_deg, r_target=1.06):
    """Point on the ray from the lake center at this angle where the normalized radius equals r_target."""
    a = math.radians(angle_deg)
    lo, hi = 0.0, 20000.0
    for _ in range(40):
        mid = (lo + hi) / 2.0
        x, y = CX + math.cos(a) * mid, CY + math.sin(a) * mid
        if terrain.lake_r(x, y) < r_target:
            lo = mid
        else:
            hi = mid
    return CX + math.cos(a) * lo, CY + math.sin(a) * lo


def look_at(frm, to):
    dx, dy, dz = to[0] - frm[0], to[1] - frm[1], to[2] - frm[2]
    yaw = math.degrees(math.atan2(dy, dx))
    pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
    return pitch, yaw


# (name, camera location (x, y, z), pitch, yaw, fov, sun (pitch, yaw), extra)
NORMAL_SUN = (-30.0, 320.0)
GOLD_SUN = (-9.0, 330.0)


def build_shots():
    shots = []

    def add(name, loc, pitch, yaw, fov=75.0, sun=NORMAL_SUN, lure=False):
        shots.append(dict(name=name, loc=loc, pitch=pitch, yaw=yaw, fov=fov, sun=sun, lure=lure))

    def shore_cam(name, angle, out=700.0, up=130.0, target_up=60.0, fov=75.0, sun=NORMAL_SUN, r=1.06):
        sx, sy = shore_point(angle, r)
        ux, uy = sx - CX, sy - CY
        n = math.hypot(ux, uy)
        cx, cy = sx + ux / n * out, sy + uy / n * out
        cz = ground_z(cx, cy) + up
        pitch, yaw = look_at((cx, cy, cz), (CX, CY, terrain.WATER_Z + target_up))
        add(name, (cx, cy, cz), pitch, yaw, fov, sun)

    add("player_view", (0.0, 2400.0, ground_z(0, 2400) + 170.0), -4.0, 90.0, 78.0)
    add("sand_low", (0.0, 2900.0, ground_z(0, 2900) + 45.0), 3.0, 90.0, 82.0)
    shore_cam("shore_sw", 225)
    shore_cam("shore_s_left", 255, out=900.0)
    shore_cam("shore_s_right", 290, out=900.0)
    shore_cam("shore_se", 320)
    shore_cam("shore_gold_a", 250, out=800.0, sun=GOLD_SUN)
    shore_cam("shore_gold_b", 300, out=800.0, sun=GOLD_SUN)
    # rocks: low and close on the shore ring (rocks sit there with 50% probability per cell)
    shore_cam("rocks_a", 262, out=260.0, up=50.0, target_up=40.0, fov=70.0, r=1.03)
    shore_cam("rocks_b", 303, out=260.0, up=55.0, target_up=40.0, fov=70.0, r=1.03)
    add("aerial", (0.0, -2200.0, 2800.0), -27.0, 90.0, 70.0)
    add("aerial_gold", (-2500.0, 400.0, 2300.0), -22.0, 65.0, 70.0, sun=GOLD_SUN)
    add("water_low", (0.0, 6200.0, terrain.WATER_Z + 35.0), 2.0, 90.0, 80.0)
    add("water_low_gold", (-800.0, 6000.0, terrain.WATER_Z + 30.0), 3.0, 80.0, 80.0, sun=GOLD_SUN)
    add("back_to_forest", (0.0, 9200.0, 500.0), -7.0, 270.0, 75.0)
    # forest edge, inside the tree line
    fx, fy = shore_point(285, 1.55)
    add("forest_edge", (fx, fy, ground_z(fx, fy) + 170.0), -3.0, 90.0, 80.0)
    # sun glare toward the sun (sun azimuth is yaw+180 of its light direction)
    add("glare_gold", (0.0, 2700.0, ground_z(0, 2700) + 120.0), 7.0, 140.0, 85.0, sun=GOLD_SUN)
    # lure floating on the water
    add("lure_close", (-120.0, 5000.0, terrain.WATER_Z + 40.0), -6.0, 62.0, 55.0, lure=True)
    add("lure_far", (0.0, 3900.0, ground_z(0, 3900) + 110.0), -2.0, 80.0, 60.0, lure=True)
    return shots


class Runner:
    def __init__(self):
        self.shots = build_shots()
        self.i = -1
        self.cam = None
        self.lure = None
        self.task = None
        self.wait = 0
        self.state = "setup"
        self.eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        self.sun = None
        for a in self.eas.get_all_level_actors():
            if a.get_actor_label() == "Sun":
                self.sun = a
        log("%d shots planned, sun actor: %s" % (len(self.shots), self.sun is not None))
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def cleanup_shot(self):
        for a in (self.cam, self.lure):
            if a:
                self.eas.destroy_actor(a)
        self.cam = self.lure = None

    def setup_shot(self, s):
        self.cam = self.eas.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(*s["loc"]), unreal.Rotator(0, s["pitch"], s["yaw"]))
        comp = self.cam.get_editor_property("camera_component")
        comp.set_editor_property("field_of_view", s["fov"])
        comp.set_editor_property("constrain_aspect_ratio", True)
        comp.set_editor_property("aspect_ratio", RES_X / float(RES_Y))
        self.cam.set_actor_rotation(unreal.Rotator(0, s["pitch"], s["yaw"]), False)   # (roll, pitch, yaw)
        if self.sun:
            self.sun.set_actor_rotation(unreal.Rotator(0, s["sun"][0], s["sun"][1]), False)
        if s["lure"]:
            cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/Fishing/BP_Lure")
            if cls:
                lx, ly = (-40.0, 5250.0) if s["name"] == "lure_close" else (60.0, 5400.0)
                self.lure = self.eas.spawn_actor_from_class(cls, unreal.Vector(lx, ly, terrain.WATER_Z + 3.0))

    def tick(self, delta):
        try:
            self.step()
        except Exception as e:
            import traceback
            log("ERROR: %s\n%s" % (e, traceback.format_exc()))
            self.finish()

    def step(self):
        if self.state == "setup":
            self.cleanup_shot()
            self.i += 1
            if self.i >= len(self.shots):
                self.finish()
                return
            s = self.shots[self.i]
            self.setup_shot(s)
            self.wait = WARMUP_TICKS
            self.state = "warmup"
        elif self.state == "warmup":
            self.wait -= 1
            if self.wait <= 0:
                s = self.shots[self.i]
                self.task = unreal.AutomationLibrary.take_high_res_screenshot(
                    RES_X, RES_Y, "%s%02d_%s.png" % (PREFIX, self.i + 1, s["name"]), camera=self.cam, force_game_view=True)
                log("shot %d/%d %s" % (self.i + 1, len(self.shots), s["name"]))
                self.wait = 0
                self.state = "shooting"
        elif self.state == "shooting":
            self.wait += 1
            if (self.task is not None and self.task.is_task_done()) or self.wait > 600:
                if self.wait > 600:
                    log("timeout waiting for shot %d" % (self.i + 1))
                self.wait = 5
                self.state = "cooldown"
        elif self.state == "cooldown":
            self.wait -= 1
            if self.wait <= 0:
                self.state = "setup"

    def finish(self):
        unreal.unregister_slate_post_tick_callback(self.handle)
        self.cleanup_shot()
        log("DONE, quitting editor without saving")
        unreal.SystemLibrary.quit_editor()


runner = Runner()
