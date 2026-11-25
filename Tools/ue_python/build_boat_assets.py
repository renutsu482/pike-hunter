# Pike Hunter - builds /Game/Boats/SM_Rowboat (procedural wooden hull with two seats) and M_Boat_Wood.
# The hull is a lofted U-profile with an inner shell, so it looks like a real boat from above and from the seat.
# Boat local axes: +X = bow, +Y = starboard, +Z = up, origin = waterline at the middle of the boat. Length 420 cm, width 150 cm.
# Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import math
import unreal

BOAT_DIR = "/Game/Boats"
LENGTH = 420.0
HALF_WIDTH = 75.0
DEPTH_BELOW = 28.0      # keel below the waterline
FREEBOARD = 42.0        # gunwale above the waterline
WALL = 5.0
SECTIONS = 24
PROFILE_POINTS = 9      # points across the U (odd, keel in the middle)


def log(m):
    unreal.log("[boat_assets] " + str(m))


def hull_width(t):
    """Half width at t in [0, 1] from stern (0) to bow (1): full amidships, pointed bow, narrow flat transom."""
    if t < 0.12:
        return HALF_WIDTH * (0.78 + 0.22 * (t / 0.12))
    if t < 0.62:
        return HALF_WIDTH
    u = (t - 0.62) / 0.38
    return HALF_WIDTH * max(0.0, (1.0 - u ** 1.7))


def keel_depth(t):
    return DEPTH_BELOW * (1.0 - 0.55 * max(0.0, (t - 0.55) / 0.45) ** 2.0)


def gunwale_height(t):
    return FREEBOARD + 16.0 * max(0.0, (t - 0.7) / 0.3) ** 2.0     # bow sweeps up


def profile_point(t, k, shrink=0.0):
    """Point k (0..PROFILE_POINTS-1) on the U profile of section t. shrink > 0 builds the inner shell."""
    x = -LENGTH / 2.0 + t * LENGTH
    w = max(0.0, hull_width(t) - shrink)
    d = keel_depth(t) - shrink
    top = gunwale_height(t)
    a = k / float(PROFILE_POINTS - 1)               # 0 = port gunwale, 1 = starboard gunwale
    s = (a - 0.5) * 2.0                              # -1..1
    y = s * w
    z = -d + (top + d) * (abs(s) ** 2.3)             # parabola-like U
    return unreal.Vector(x, y, z)


def build_mesh():
    verts, tris = [], []

    def add_vertex(p):
        verts.append(p)
        return len(verts) - 1

    outer = [[add_vertex(profile_point(i / float(SECTIONS - 1), k)) for k in range(PROFILE_POINTS)] for i in range(SECTIONS)]
    inner = [[add_vertex(profile_point(i / float(SECTIONS - 1), k, WALL)) for k in range(PROFILE_POINTS)] for i in range(SECTIONS)]

    def quad(a, b, c, d, flip=False):
        # corners in order around the quad
        if flip:
            tris.append(unreal.IntVector(a, c, b))
            tris.append(unreal.IntVector(a, d, c))
        else:
            tris.append(unreal.IntVector(a, b, c))
            tris.append(unreal.IntVector(a, c, d))

    for i in range(SECTIONS - 1):
        for k in range(PROFILE_POINTS - 1):
            quad(outer[i][k], outer[i + 1][k], outer[i + 1][k + 1], outer[i][k + 1])               # outer skin
            quad(inner[i][k], inner[i + 1][k], inner[i + 1][k + 1], inner[i][k + 1], flip=True)    # inner skin (faces up)
        # rim: join outer and inner at both gunwales
        for k in (0, PROFILE_POINTS - 1):
            quad(outer[i][k], outer[i + 1][k], inner[i + 1][k], inner[i][k], flip=(k == 0))
    # transom (stern wall): close the back with the outer and inner skins
    for k in range(PROFILE_POINTS - 1):
        quad(outer[0][k], outer[0][k + 1], inner[0][k + 1], inner[0][k], flip=False)

    # two seats (thin boxes) across the boat
    def box(cx, cy, cz, sx, sy, sz):
        base = len(verts)
        for dx in (-1, 1):
            for dy in (-1, 1):
                for dz in (-1, 1):
                    verts.append(unreal.Vector(cx + dx * sx, cy + dy * sy, cz + dz * sz))
        idx = lambda dx, dy, dz: base + (dx + 1) // 2 * 4 + (dy + 1) // 2 * 2 + (dz + 1) // 2
        faces = [
            ((1, -1, -1), (1, 1, -1), (1, 1, 1), (1, -1, 1)),     # +X
            ((-1, 1, -1), (-1, -1, -1), (-1, -1, 1), (-1, 1, 1)),  # -X
            ((-1, 1, -1), (-1, 1, 1), (1, 1, 1), (1, 1, -1)),      # +Y
            ((-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1)),  # -Y
            ((-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)),      # +Z
            ((-1, -1, -1), (-1, 1, -1), (1, 1, -1), (1, -1, -1)),  # -Z
        ]
        for f in faces:
            a, b, c, d = [idx(*p) for p in f]
            tris.append(unreal.IntVector(a, b, c))
            tris.append(unreal.IntVector(a, c, d))

    box(-40.0, 0.0, 12.0, 14.0, HALF_WIDTH - 10.0, 3.0)
    box(60.0, 0.0, 12.0, 14.0, HALF_WIDTH - 16.0, 3.0)

    lists = unreal.GeometryScript_List
    mesh = unreal.DynamicMesh()
    mesh.add_vertices_to_mesh(lists.convert_array_to_vector_list(verts))
    mesh.add_triangles_to_mesh(lists.convert_array_to_triangle_list(tris))
    mesh.recompute_normals(unreal.GeometryScriptCalculateNormalsOptions())
    log("boat mesh: %d vertices, %d triangles" % (mesh.get_vertex_count(), mesh.get_triangle_count()))
    return mesh


def build_material():
    name = "M_Boat_Wood"
    path = "%s/%s" % (BOAT_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(name, BOAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    lib = unreal.MaterialEditingLibrary
    base = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 0)
    base.set_editor_property("constant", unreal.LinearColor(0.16, 0.085, 0.04, 1.0))
    lib.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 150)
    rough.set_editor_property("r", 0.72)
    lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mat.set_editor_property("two_sided", True)      # the hull is an open shell, keep both faces visible
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(path)
    log("saved " + path)
    return mat


def make_static_mesh(mesh, name, material):
    path = "%s/%s" % (BOAT_DIR, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    sm = unreal.EditorAssetLibrary.duplicate_asset("/Engine/BasicShapes/Plane", path)
    if sm is None:
        raise RuntimeError("could not create " + path)
    opts = unreal.GeometryScriptCopyMeshToAssetOptions()
    opts.set_editor_property("enable_recompute_normals", False)
    opts.set_editor_property("enable_recompute_tangents", True)
    enum_cls = unreal.GeometryScriptGenerateLightmapUVOptions
    off = [m for m in dir(enum_cls) if m.isupper() and "DO_NOT" in m]
    if off:
        opts.set_editor_property("generate_lightmap_u_vs", getattr(enum_cls, off[0]))
    opts.set_editor_property("replace_materials", True)
    opts.set_editor_property("new_materials", [material])
    opts.set_editor_property("new_material_slot_names", [unreal.Name("Wood")])
    unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(mesh, sm, opts, unreal.GeometryScriptMeshWriteLOD(False, 0))
    body = sm.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    unreal.EditorAssetLibrary.save_asset(path)
    log("saved " + path)


def main():
    if not unreal.EditorAssetLibrary.does_directory_exist(BOAT_DIR):
        unreal.EditorAssetLibrary.make_directory(BOAT_DIR)
    mat = build_material()
    make_static_mesh(build_mesh(), "SM_Rowboat", mat)


try:
    main()
except Exception as e:
    import traceback
    log("FAILED: %s" % e)
    log(traceback.format_exc())
