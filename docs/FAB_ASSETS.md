# Fab asset manifest

Third-party assets live in the Epic account's Fab library, not in Git. Re-download them from Fab (My Library) when setting up a new machine.
All are free with the Fab Standard License (checked in the download dialog on 2026-11-23). Licenses were not shown on the listing pages, so re-check before shipping.

| Asset | Seller | Fab listing | Downloaded as | In Git? |
|---|---|---|---|---|
| temperate Vegetation: Spruce Forest | Project Nature | https://www.fab.com/listings/f8044501-17a2-498f-b198-5f1bc71ee87a | "Add to Project" (version 5.4, closest to 5.8), 1.46 GB, copied to `Content/PN_interactiveSpruceForest/` | **No** (gitignored, too big) |
| Forest Floor | Quixel Megascans | https://www.fab.com/listings/dae56d09-862c-4f77-9e72-a41281c49633 | texture set 2K zip (32.6 MB) | only the imported, resized textures |
| Granite Rock | Quixel Megascans | https://www.fab.com/listings/d1777536-668e-47c7-8506-e600d0900eed | FBX High quality (57.8 MB) | only the imported, resized assets |
| Nordic Forest Cluster Rock Small | Quixel Megascans | https://www.fab.com/listings/f186c225-178a-482b-a122-5508a318a4f0 | FBX High quality (67.9 MB) | only the imported, resized assets |
| Mossy Rock Formation | Quixel Megascans | https://www.fab.com/listings/3acf7891-dfe0-45da-b210-813fdc3d1f77 | FBX High quality (62.9 MB) | only the imported, resized assets |

Downloaded files sit in `C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\FabLibrary\`.
Rules: never commit a whole Fab pack. Import only the meshes/textures we use (textures resized to 2K), and keep the GitHub LFS quota (10 GiB) in mind.

## Poly Haven (CC0) — gerçek kayalar (2026-12-05)
- oulder_01, ock_moss_set_01 (kaya 01 + 03): https://polyhaven.com/ — CC0 (atıf gerekmez). Dönüşüm: glTF 2K -> UE (`Tools/ue_python/import_real_rocks.py`), /Game/Lake/RealRocks, kopyalar `/Game/Lake/Rocks/*_Real`.
- Ayrıca içe aktarıldı ama kullanılmıyor: ock_07, ock_09 (küçük taşlar, RealRocks).
