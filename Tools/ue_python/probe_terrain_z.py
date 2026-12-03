import importlib.util
spec = importlib.util.spec_from_file_location("t", "D:/pike-hunter/Tools/ue_python/build_lake_assets.py")
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
out = ["%d %.1f" % (y, m.height_and_color(0.0, float(y))[0]) for y in range(3800, 5600, 100)]
open("D:/pike-hunter/PikeHunter/Saved/terrain_z.txt", "w").write("\n".join(out))
