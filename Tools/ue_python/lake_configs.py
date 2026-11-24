# Pike Hunter - per-lake generator settings shared by build_lake_variant.py and capture_lake_review.py.
# Lake 01 keeps its own constants in build_lake_assets.py / build_lake_level.py; this file covers the extra lakes.

VARIANTS = {
    # Misty Lake: small enclosed basin, shallow, thick low fog, early light, dense forest, many rocks on the shore.
    "lake_02": dict(
        level="/Game/Lake/Lvl_Lake02", mesh="SM_Lake02Terrain",
        half_size=22000.0, cells=440,
        center=(0.0, 7500.0), radii=(5200.0, 4300.0), depth=320.0, hills=1500.0,
        water_scale=(1.45, 1.2, 1.0), player_xy=(0.0, 2600.0),
        sun_rot=(-18.0, 330.0, 0.0), sun_intensity=4.5, sky_intensity=1.2,
        fog_density=0.018, fog_falloff=0.35, fog_color=(0.34, 0.40, 0.46), fog_start=0.0,
        forest_seed=21, rock_seed=33, tree_grid=700.0, shore_clear_r=1.10,
    ),
    # Deep Lake: big open lake, deep water, long views, lighter forest.
    "lake_03": dict(
        level="/Game/Lake/Lvl_Lake03", mesh="SM_Lake03Terrain",
        half_size=32000.0, cells=520,
        center=(0.0, 13000.0), radii=(11000.0, 8500.0), depth=1400.0, hills=1300.0,
        water_scale=(2.3, 1.85, 1.0), player_xy=(0.0, 2800.0),
        sun_rot=(-35.0, 315.0, 0.0), sun_intensity=6.5, sky_intensity=1.0,
        fog_density=0.004, fog_falloff=0.15, fog_color=None, fog_start=0.0,
        forest_seed=41, rock_seed=55, tree_grid=1000.0, shore_clear_r=1.18,
    ),
}
