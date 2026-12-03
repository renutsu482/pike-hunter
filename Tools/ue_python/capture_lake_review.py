# Pike Hunter - takes review screenshots (1280x720) of a lake level from several cameras so Claude can LOOK at the result.
# Started by Tools/capture_lake_review.ps1 inside the normal editor window (rendering needs the GPU):
#   UnrealEditor.exe PikeHunter.uproject <level> -ExecCmds="py capture_lake_review.py"   (env PIKE_LAKE = lake_01 | lake_02 | lake_03)
# Spawns temporary cameras only, NEVER saves the level (the editor quits without saving).
import importlib.util
import math
import os
import unreal

RES_X, RES_Y = 1280, 720
WARMUP_TICKS = 30
BASE = "D:/pike-hunter/Tools/ue_python/"
KEY = os.environ.get("PIKE_LAKE", "lake_01")
PREFIX = "review_%s_" % KEY


def log(msg):
    unreal.log("[capture_lake_review] " + str(msg))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


terrain = load("build_lake_assets", BASE + "build_lake_assets.py")
PLAYER_XY = (0.0, 2400.0)
if KEY != "lake_01":
    cfg = load("lake_configs", BASE + "lake_configs.py").VARIANTS[KEY]
    terrain.HALF_SIZE = cfg["half_size"]
    terrain.LAKE_CENTER = cfg["center"]
    terrain.LAKE_RADII = cfg["radii"]
    terrain.LAKE_DEPTH = cfg["depth"]
    terrain.HILL_HEIGHT = cfg["hills"]
    PLAYER_XY = cfg["player_xy"]
CX, CY = terrain.LAKE_CENTER


def ground_z(x, y):
    z, _ = terrain.height_and_color(x, y)
    return max(z, terrain.WATER_Z)


def shore_point(angle_deg, r_target=1.06):
    a = math.radians(angle_deg)
    lo, hi = 0.0, 40000.0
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
    return math.degrees(math.atan2(dz, math.hypot(dx, dy))), math.degrees(math.atan2(dy, dx))


def build_shots():
    shots = []

    def add(name, loc, pitch, yaw, fov=78.0):
        shots.append(dict(name=name, loc=loc, pitch=pitch, yaw=yaw, fov=fov))

    if os.environ.get("PIKE_ASSET_SHOTS"):
        # fishing visuals (step 5.6): temporary actors (never saved) lined up in front of the player start
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        px, py = PLAYER_XY
        gz = ground_z(px, py + 600.0)

        def put(path, loc, yaw=0.0, scale=1.0):
            m = unreal.EditorAssetLibrary.load_asset(path)
            if not m:
                log("missing " + path)
                return
            a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw))
            a.get_editor_property("static_mesh_component").set_editor_property("static_mesh", m)
            a.set_actor_scale3d(unreal.Vector(scale, scale, scale))

        names = ["Pike", "Perch", "Zander", "Carp", "Catfish"]
        for i, n in enumerate(names):
            put("/Game/Fishing/Visuals/SM_Fish_" + n, (px - 330.0 + i * 165.0, py + 520.0, gz + 120.0), 0.0, 1.35)
        for i, n in enumerate(names):
            add("fish_" + n.lower(), (px - 330.0 + i * 165.0 + 20.0, py + 300.0, gz + 135.0), -2.0, 90.0, 40.0)
        # the angler as other players see it (BP character in reference pose, no owner): body, third person rod, cap
        bp_cls = unreal.EditorAssetLibrary.load_blueprint_class("/Game/FirstPerson/Blueprints/BP_FirstPersonCharacter")
        if bp_cls:
            ch = eas.spawn_actor_from_class(bp_cls, unreal.Vector(px + 700.0, py + 420.0, gz + 100.0), unreal.Rotator(0.0, 0.0, 270.0))
            log("spawned character: %s" % ch)
            # BeginPlay does not run in the editor, so attach the cap and the third person rod here with the BP's own offsets
            cdo = unreal.get_default_object(bp_cls)
            tp_mesh = ch.get_editor_property("mesh")
            for mesh_path, sock, loc_prop, rot_prop in (("/Game/Characters/Angler/SM_Angler_Cap", "head", "cap_location", "cap_rotation"),
                                                         ("/Game/Fishing/Visuals/SM_Rod", "HandGrip_R", "rod_tp_location", "rod_tp_rotation")):
                part = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(px, py, gz))
                part.get_editor_property("static_mesh_component").set_editor_property("static_mesh", unreal.EditorAssetLibrary.load_asset(mesh_path))
                sock_tf = tp_mesh.get_socket_transform(sock, unreal.RelativeTransformSpace.RTS_WORLD)
                rel_tf = unreal.Transform(cdo.get_editor_property(loc_prop), cdo.get_editor_property(rot_prop), unreal.Vector(1.0, 1.0, 1.0))
                world_tf = rel_tf.multiply(sock_tf)
                part.set_actor_transform(world_tf, False, False)
                log("attached %s to %s: part at %s, socket at %s" % (mesh_path.split("/")[-1], sock, part.get_actor_location(), tp_mesh.get_socket_location(sock)))
                # what relative transform (in the socket frame) puts the part upright / pointing forward in the CHARACTER frame? (printed for tuning)
                char_rot = ch.get_actor_rotation()
                want_pitch = 0.0 if sock == "head" else 20.0
                want_world = unreal.Transform(sock_tf.translation + (unreal.Vector(0.0, 0.0, 14.0) if sock == "head" else unreal.Vector(0.0, 0.0, 0.0)),
                                              unreal.Rotator(0.0, want_pitch, char_rot.yaw), unreal.Vector(1.0, 1.0, 1.0))
                need = want_world.multiply(sock_tf.inverse())
                log("TUNE %s: rel location %s rel rotation %s" % (sock, need.translation, need.rotation.rotator()))
            add("char_full", (px + 700.0, py - 40.0, gz + 130.0), -2.0, 90.0, 40.0)
            add("char_head", (px + 700.0 - 150.0, py + 200.0, gz + 190.0), -6.0, 62.0, 40.0)
        # rod + gloved hands as the first person view builds them: handle + first segments chained along +X, hands at the same transform
        bx, by, bz = px - 40.0, py + 260.0, gz + 150.0
        put("/Game/Fishing/Visuals/SM_Rod_Handle", (bx, by, bz), 90.0, 1.0)
        for si in range(4):
            put("/Game/Fishing/Visuals/SM_Rod_Seg_%d" % si, (bx, by + 45.0 + si * 24.4, bz), 90.0, 1.0)
        put("/Game/Fishing/Visuals/SM_FP_Hand_R", (bx, by, bz), 90.0, 1.0)
        put("/Game/Fishing/Visuals/SM_FP_Hand_L", (bx, by, bz), 90.0, 1.0)
        add("hands_fp", (bx + 22.0, by - 55.0, bz + 34.0), -22.0, 90.0, 70.0)
        add("hands_side", (bx + 60.0, by + 30.0, bz + 6.0), 0.0, 180.0, 55.0)
        put("/Game/Fishing/Visuals/SM_Rod", (px - 150.0, py + 520.0, gz + 330.0), 0.0, 1.0)
        add("rod", (px + 20.0, py + 280.0, gz + 360.0), -3.0, 90.0, 70.0)
        put("/Game/Fishing/Visuals/SM_Lure_Jerkbait", (px + 250.0, py + 460.0, gz + 300.0), 0.0, 3.0)
        put("/Game/Fishing/Visuals/SM_Lure_Spoon", (px + 330.0, py + 460.0, gz + 300.0), 0.0, 3.0)
        put("/Game/Fishing/Visuals/SM_Lure_Float", (px + 420.0, py + 460.0, gz + 300.0), 0.0, 3.0)
        put("/Game/Characters/Angler/SM_Angler_Cap", (px + 520.0, py + 460.0, gz + 300.0), 90.0, 3.0)
        add("lure_jerk", (px + 250.0, py + 395.0, gz + 303.0), 0.0, 90.0, 40.0)
        add("lure_spoon", (px + 330.0, py + 395.0, gz + 303.0), 0.0, 90.0, 40.0)
        add("lure_float", (px + 420.0, py + 395.0, gz + 303.0), 0.0, 90.0, 40.0)
        return shots
    # boat dock (step 4.2): one shot from the land side, one from the water side, one from above
    for act in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if act.get_actor_label() == "BoatDock":
            d = act.get_actor_location()
            dz = d.z
            add("dock_land", (d.x + 250.0, d.y - 900.0, dz + 200.0), -10.0, 105.0)
            add("dock_water", (d.x - 300.0, d.y + 1100.0, dz + 160.0), -6.0, -75.0)
            add("dock_top", (d.x, d.y + 100.0, dz + 900.0), -80.0, 90.0, 60.0)
            # temporary rowboat at the BoatSpawn point (never saved) to check the model and its scale
            boat_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Boats/SM_Rowboat")
            if boat_mesh:
                eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
                b = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(d.x, d.y + 400.0, terrain.WATER_Z + 5.0), unreal.Rotator(0.0, 0.0, 90.0))
                b.get_editor_property("static_mesh_component").set_editor_property("static_mesh", boat_mesh)
                add("boat_close", (d.x + 350.0, d.y + 150.0, dz + 220.0), -14.0, 150.0)
                add("boat_side", (d.x + 600.0, d.y + 400.0, terrain.WATER_Z + 150.0), -6.0, 180.0)
    if os.environ.get("PIKE_ONLY_DOCK"):
        return shots

    px, py = PLAYER_XY
    add("player_view", (px, py, ground_z(px, py) + 170.0), -4.0, 90.0)
    add("player_left", (px, py, ground_z(px, py) + 170.0), -3.0, 55.0)
    add("player_right", (px, py, ground_z(px, py) + 170.0), -3.0, 125.0)
    for name, ang in (("shore_sw", 225), ("shore_se", 315), ("shore_e", 355)):
        sx, sy = shore_point(ang, 1.06)
        ux, uy = sx - CX, sy - CY
        n = math.hypot(ux, uy)
        cx, cy = sx + ux / n * 700.0, sy + uy / n * 700.0
        cz = ground_z(cx, cy) + 130.0
        pitch, yaw = look_at((cx, cy, cz), (CX, CY, terrain.WATER_Z + 60.0))
        add(name, (cx, cy, cz), pitch, yaw)
    span = terrain.LAKE_RADII[1]
    add("aerial_south", (CX, CY - span * 1.8, 2600.0 + span * 0.35), -24.0, 90.0, 70.0)
    add("aerial_side", (CX - terrain.LAKE_RADII[0] * 1.6, CY - span * 0.6, 2200.0 + span * 0.25), -22.0, 40.0, 70.0)
    add("water_low", (CX, CY - span * 0.5, terrain.WATER_Z + 40.0), 2.0, 90.0)
    fx, fy = shore_point(270, 1.6)
    add("forest_edge", (fx, fy, ground_z(fx, fy) + 170.0), -3.0, 90.0)
    return shots


class Runner:
    def __init__(self):
        self.shots = build_shots()
        self.i = -1
        self.cam = None
        self.task = None
        self.wait = 0
        self.state = "setup"
        self.eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        log("%d shots planned for %s" % (len(self.shots), KEY))
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def cleanup_shot(self):
        if self.cam:
            self.eas.destroy_actor(self.cam)
        self.cam = None

    def setup_shot(self, s):
        self.cam = self.eas.spawn_actor_from_class(unreal.CameraActor, unreal.Vector(*s["loc"]), unreal.Rotator(0, s["pitch"], s["yaw"]))
        comp = self.cam.get_editor_property("camera_component")
        comp.set_editor_property("field_of_view", s["fov"])
        comp.set_editor_property("constrain_aspect_ratio", True)
        comp.set_editor_property("aspect_ratio", RES_X / float(RES_Y))
        self.cam.set_actor_rotation(unreal.Rotator(0, s["pitch"], s["yaw"]), False)   # (roll, pitch, yaw)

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
            self.setup_shot(self.shots[self.i])
            self.wait = int(os.environ.get("PIKE_FIRST_WARMUP", WARMUP_TICKS)) if self.i == 0 else WARMUP_TICKS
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
