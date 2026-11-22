# Pike Hunter - probe 3: template lighting values, level API availability, GeometryScript mesh building API names.
import unreal, os

lines = []
def log(m):
    lines.append(str(m)); unreal.log("[probe3] " + str(m))

# 1) Which level / actor APIs work in this (commandlet) context?
for n in ["EditorLoadingAndSavingUtils", "EditorLevelLibrary", "EditorActorSubsystem", "LevelEditorSubsystem"]:
    log("%s: %s" % (n, hasattr(unreal, n)))
try:
    ok = unreal.EditorLoadingAndSavingUtils.load_map("/Game/FirstPerson/Lvl_FirstPerson")
    log("load_map ok: %s" % ok)
    actors = unreal.EditorLevelLibrary.get_all_level_actors()
    log("actors in template level: %d" % len(actors))
    for a in actors:
        cls = a.get_class().get_name()
        if cls in ("DirectionalLight", "SkyLight", "SkyAtmosphere", "ExponentialHeightFog", "VolumetricCloud", "PostProcessVolume", "PlayerStart", "WorldSettings"):
            log("ACTOR %s (%s) loc=%s rot=%s" % (a.get_name(), cls, a.get_actor_location(), a.get_actor_rotation()))
            comp_names = {"DirectionalLight": "light_component", "SkyLight": "light_component"}
            if cls == "DirectionalLight":
                c = a.get_editor_property("light_component")
                for p in ["intensity", "light_color", "use_temperature", "temperature", "atmosphere_sun_light", "cast_shadows"]:
                    try: log("   dirlight.%s = %s" % (p, c.get_editor_property(p)))
                    except Exception as e: log("   dirlight.%s ERR %s" % (p, e))
            if cls == "SkyLight":
                c = a.get_editor_property("light_component")
                for p in ["intensity", "real_time_capture", "source_type", "mobility"]:
                    try: log("   skylight.%s = %s" % (p, c.get_editor_property(p)))
                    except Exception as e: log("   skylight.%s ERR %s" % (p, e))
            if cls == "ExponentialHeightFog":
                c = a.get_editor_property("component")
                for p in ["fog_density", "fog_height_falloff", "fog_inscattering_color", "volumetric_fog"]:
                    try: log("   fog.%s = %s" % (p, c.get_editor_property(p)))
                    except Exception as e: log("   fog.%s ERR %s" % (p, e))
except Exception as e:
    log("level probe ERROR: %s" % e)

# 2) GeometryScript API names for building a mesh from arrays
for cls_name in ["GeometryScriptLibrary_MeshBasicEditFunctions", "GeometryScriptLibrary_StaticMeshFunctions",
                 "GeometryScriptLibrary_MeshNormalsFunctions", "GeometryScriptLibrary_MeshUVFunctions",
                 "GeometryScriptLibrary_MeshPrimitiveFunctions", "GeometryScriptLibrary_MeshSubdivideFunctions",
                 "GeometryScriptLibrary_MeshMaterialFunctions", "GeometryScriptLibrary_MeshVertexColorFunctions"]:
    c = getattr(unreal, cls_name, None)
    if c is None:
        log("%s: MISSING" % cls_name); continue
    names = [n for n in dir(c) if not n.startswith("_") and n.islower()]
    keep = [n for n in names if any(k in n for k in ["add_vert", "add_tri", "append_subdiv", "append_rect", "copy_mesh_to_static", "recompute_normals", "set_mesh_uv", "auto_generate", "set_all_mesh_material", "set_vertex_color", "set_all_mesh_vertex_colors", "set_num_uv", "set_vertex_pos", "get_vertex_pos", "append_grid", "new_static"])]
    log("%s: %s" % (cls_name, ", ".join(keep) if keep else "(none matched) all=" + ", ".join(names[:12])))
for n in ["DynamicMesh", "GeometryScriptDebug", "GeometryScriptMeshReadLOD", "GeometryScriptMeshWriteLOD", "GeometryScriptCopyMeshToAssetOptions", "GeometryScriptRecomputeNormalsOptions", "GeometryScriptPrimitiveOptions", "GeometryScriptMeshSelection"]:
    log("%s: %s" % (n, hasattr(unreal, n)))

# 3) Engine water-related content we could use
reg = unreal.AssetRegistryHelpers.get_asset_registry()
for p in ["/Engine/EngineMaterials", "/Engine/BasicShapes"]:
    try:
        a = reg.get_assets_by_path(p, recursive=False)
        log("%s: %s" % (p, ", ".join(sorted(str(x.asset_name) for x in a))[:600]))
    except Exception as e:
        log("%s ERR %s" % (p, e))

with open(os.path.join(unreal.SystemLibrary.get_project_saved_directory(), "python_probe3.txt"), "w", encoding="utf-8") as f:
    f.write("\n".join(lines))
