import unreal
unreal.log("[probe_noise] NoiseFunction: " + ", ".join(n for n in dir(unreal.NoiseFunction) if n.isupper()))
n = unreal.MaterialEditingLibrary.create_material_expression(unreal.load_asset("/Game/Fishing/Visuals/M_Fish"), unreal.MaterialExpressionNoise, 0, 0)
unreal.log("[probe_noise] Noise props: " + ", ".join(p for p in dir(n) if not p.startswith("_") and p.islower() and not callable(getattr(n, p, None)))[:600])
unreal.log("[probe_noise] has LocalPosition: %s" % hasattr(unreal, "MaterialExpressionLocalPosition"))
