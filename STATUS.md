# STATUS: Pike Hunter

Son güncelleme: 2026-11-23
**Mevcut faz: Faz 1 (Dikey dilim) hazırlık. Faz 0 tamamlandı (2026-11-23).**

## Faz 0 özeti (bitti)
Bitti ölçütü (GDD): boş sahnede yürüyen/bakan karakter, 60 FPS, repo hazır. Üçü de sağlandı.
- UE 5.8.4 (`D:\UnrealEngine\UE_5.8`), VS 2026 Community, proje `D:\pike-hunter\PikeHunter\` (First Person C++ şablonu), Git + LFS.
- Render baseline: GI None, yansıma Screen Space, VSM / ray tracing / path tracing / Substrate / MegaLights kapalı, **Nanite açık**. Project Settings ekran görüntüleriyle doğrulandı.
- FPS: önce 68.67, render ayarlarından sonra **118.88 FPS** (8.41 ms, GPU 7.14 ms, VRAM 2.12/5.08 GB). Not: RenderRes %86.1 ve kamera gökyüzüne bakıyordu, birebir aynı koşul değil. Hedef 60 FPS rahat geçiliyor.
- İlk komut satırı derlemesi başarılı: `Build.bat PikeHunterEditor Win64 Development`, 0 hata, 82 sn, MSVC `14.50.35717` + SDK 10.0.26100.0.
- Cursor: Anysphere C/C++ (clangd içerir) + C#. `PikeHunter/compile_commands.json` = UE'nin `.vscode/compileCommands_PikeHunter.json` kopyası (gitignore'da), `PikeHunter/.clangd` ile `/std:c++20`. Yeni `.cpp`/`.h` eklenince kopya yenilenir. `UBT GenerateClangDatabase` çalışmaz (clang-cl yok).
- Yedek: GitHub **private** `renutsu482/pike-hunter` (HTTPS). LFS kotası 10 GiB depolama + 10 GiB/ay bant (güncel kullanım ~155 MB).
- Oynanış testi: Play'de klavye (WASD, boşluk, fare) çalışıyor.

## Faz 1 planı (dikey dilim, solo, çok küçük)
Bitti ölçütü: 10 dakika oynayınca "eğlenceli mi?" sorusuna evet.
- [ ] **1.1 Olta ve atış:** basılı tut, güç dolsun, bırakınca yem fırlasın (sunucu yetkili).
  - [x] C++ (Cursor, commit `63dd765`, derleme 169 sn, 0 hata 0 uyarı): `Fishing/` altında `FishingTypes`, `FishingRodData` (DataAsset), `Lure` (ALure), `FishingComponent`; karakterde `FishingComponent`, `CastAction`, `ReelAction`. Güç yalnızca sunucu zamanından hesaplanıyor, RPC'de parametre yok.
  - [x] Editör işleri (Claude, computer use ile, 2026-11-23): `Content/Fishing/` (`DA_BasicRod`: 1.5 sn / 600 / 2200 / 12° / 1.0 / 80 cm, `Lure Class = BP_Lure`; `BP_Lure`: Lure alt sınıfı + 0.1 ölçekli Sphere mesh, `NoCollision`), `Content/Input/Actions/IA_Cast` + `IA_Reel`, `IMC_Default` eşlemeleri (Cast: Sol Fare + Gamepad Right Trigger Digital; Reel: R + Gamepad Face Button Left), `BP_FirstPersonCharacter`: `FishingComponent.RodData = DA_BasicRod`, `CastAction`, `ReelAction`. Hepsi kaydedildi.
  - [x] Play testi (klavye+fare): basılı tutunca "Cast power: 70%" yazısı çıktı, bırakınca `LogPikeFishing: Cast: power 1.00, speed 2200 cm/s`, yem gökyüzünde uçtu (beyaz küre). Kısa tıklama `power 0.01, speed 622` verdi ve `Lure ... landed` günlüğe düştü. Sunucu yetkili güç hesabı çalışıyor. R = toplama (günlüğe yazılmıyor).
  - [ ] Gamepad testi yapılmadı (eşlemeler yapıldı, fiziksel gamepad ile denenecek).
  - Kalan küçük işler: yem yere inince tekrar atmak için R gerekiyor; güç göstergesi geçici yazı (UI Adım 1.4+); arena dışında zemin yok, uzağa atılan yem hiç inmiyor ve silinmiyor (Adım 1.2'de su/zemin ve yem ömrü).
  - Bilinen sınırlar: yem yere inince tekrar atmak için önce R ile toplamak gerekiyor (durum LureLanded). `ChargeStartServerTime` `float` (uzun oturumda hassasiyet kaybı olabilir, gerekirse `double`). Yeni dosyalar için `compile_commands.json` kopyası yenilenecek (UE'de Tools → Generate Visual Studio Code Project, sonra kopyala).
- [x] **1.2 Su yüzeyi (basit su, karar 2026-11-23, tamamlandı):** büyük düzlem + yem için C++ su hacmi (`AFishingWater`), yem suyun yüzeyinde dursun (`LureInWater`). Water eklentisi kullanılmıyor (deneysel 0.1, Landmass + Niagara ister). İlk materyal basit translucent mavi, `Single Layer Water` materyali FPS ölçülerek sonra denenecek.
  - [x] C++ (Cursor, commit `5eb3b42`, derleme 101 sn, 0 hata 0 uyarı): `AFishingWater` (kutu hacmi + yüzey mesh'i, sadece sunucu overlap), `ALure::EnterWater`, replike `bInWater`, `EFishingState::LureInWater`, `MaxLureFlightTimeSeconds` (6 sn), yerde tekrar atışta otomatik toplama.
  - [x] Editör (Claude, computer use): `M_WaterSimple` (Translucent, Base Color 0F6E8C, Opacity 0.6), `BP_FishingWater` (SurfaceMesh = SM_Plane + M_WaterSimple), `Lvl_FirstPerson` içinde su aktörü: konum (2000, 0, -140), ölçek (0.2, 0.2, 1) = yaklaşık 20 m x 20 m, yüzey zeminden ~10 cm yukarıda. Hepsi kaydedildi.
  - [x] Test (PIE, klavye+fare): kısa atış yere düştü (`landed at X=562`), 6 sn dolunca otomatik toplama çalıştı (`Lure did not land within 6.0 seconds`), orta güç `Cast: power 0.34, speed 1139` → **`Lure ... entered water ... at (X=1359.34, Z=10.00)`**, yem yüzeyde duruyor. Not: tam güç (2200 cm/s) havuzun ötesine, arenadan dışarı düşer; havuzun ortasındaki silindirin tepesine inen yem suya girmez (`landed`, Z≈310).
  - [x] FPS (PIE, havuza bakarken, RenderRes %86.1): su açık **81.7 FPS / Frame 12.24 ms / GPU 11.50 ms**; `showflag.translucency 0` (su kapalı) **81.7 FPS / GPU 11.56 ms**. Su maliyeti ölçülemeyecek kadar küçük. Not: bu kadraj gökyüzü/kapanış kadrajından (110 FPS, GPU 7.3 ms) daha ağır, çünkü arenanın tamamını görüyor. 60 FPS hedefinin (16.6 ms) üzerinde.
  - [ ] Gamepad testi hâlâ yapılmadı.
  - Görsel: su şimdilik düz gri-mavi bir plaka (translucent, aydınlatma etkisiyle soluk). Dalga, yansıma, kıyı köpüğü, `Single Layer Water` Adım 1.3 ve sonrasında. Yem suya girince su sıçraması/dalga/ses yok.
- [x] **Python altyapısı (2026-11-23):** `PythonScriptPlugin` + `EditorScriptingUtilities` etkin (sadece Editor hedefi), `Tools/run_ue_python.ps1` ile editör penceresi açmadan betik çalışıyor (`UnrealEditor-Cmd.exe -run=PythonScript`, kaynak kodundan doğrulandı). `probe.py`/`probe_lake.py` ile 5.8'de şu API'ler doğrulandı: `EditorAssetLibrary`, `EditorLevelLibrary`, `LevelEditorSubsystem`, `AssetToolsHelpers`, `MaterialEditingLibrary`, `MaterialFactoryNew`, `BlueprintFactory`, `WorldFactory`, `MaterialExpressionSingleLayerWaterMaterialOutput`, `GeometryScript*` (275 sınıf), `Landscape*` (65), `Foliage*`, `SkyAtmosphere`, `ExponentialHeightFog`, `VolumetricCloud`. **Eksik:** `InputActionFactory`, `LandscapeEditorUtils`.
- [ ] **1.3 Göl haritası ve görsel (Python ile), iskelet kuruldu (2026-11-23):**
  - [x] `Tools/ue_python/build_lake_assets.py` + `build_lake_level.py` (yinelenebilir, editör kapalıyken `Tools\run_ue_python.ps1` ile): `Content/Lake/SM_LakeTerrain` (GeometryScript ile üretilen 400 m x 400 m arazi, 25.9k köşe / 51.2k üçgen, düzensiz kıyı + göl yatağı + tepeler, karmaşık çarpışma), `M_LakeTerrain_Simple` (dünya yüksekliğine göre göl yatağı/kum/çimen/orman rengi), `M_LakeWater_SLW` (Single Layer Water, scattering/absorption ile), `Lvl_Lake01` (arazi, `BP_FishingWater` gölü kaplar, güneş 6 lux, SkyAtmosphere, SkyLight, sis, PlayerStart güney kıyıda).
  - [x] FPS (PIE, 1315x750 RenderRes): **113 FPS, Frame 8.8 ms, GPU 5.7 ms**, Draws 196, Prims 495K. Su ve arazi maliyeti düşük.
  - [x] Python/API dersleri: GeometryScript işlevleri 5.8'de `DynamicMesh` metodu, listeler `GeometryScript_List.convert_array_to_*` ile dönüştürülür; `StaticMeshFactory` yok (motorun Plane mesh'i kopyalanıp `copy_mesh_to_static_mesh` ile doldurulur); materyal düğümlerinde tek girişli pin adı `""`, çok girişlilerde `A/B/Alpha`; SLW çıktı düğümü ana düğüme bağlanmaz; vertex color mesh'e geçmedi (materyal yükseklikten renklendiriyor).
  - [ ] Görsel sorunlar: zemin hâlâ sade ve soluk (sis/pozlama), su düz ve soluk, kıyıda tırtıklı çizgi (düşük çözünürlük), ağaç/saz/kaya yok, iskele yok, gökyüzü basit.
  - [ ] Atış testi `Lvl_Lake01`'de yapılamadı (bu oturumda oyun penceresi fare girişini yakalamadı). Eski arenada çalışıyordu, kod değişmedi. Sen denemelisin.
  - [x] Fab asset'leri indirildi (Claude, Epic Launcher'ı computer use ile kullandı, 2026-11-23): Spruce Forest "Add to Project" ile `Content/PN_interactiveSpruceForest/` (1.46 GB, UE 5.4 sürümü seçildi çünkü 5.8 işaretli değil, **Git'te yok**, `.gitignore`'da); Forest Floor 2K texture set; Granite Rock, Nordic Forest Cluster Rock Small, Mossy Rock Formation FBX High quality (4K JPG dokularla). İndirilenler `C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\FabLibrary\`. Liste: `docs/FAB_ASSETS.md`.
  - [x] **Orman:** `build_lake_level.py` `/Game/PN_interactiveSpruceForest/Meshes` içinden (3 full, 4 half, 5 small, yüksek ve düşük poligon) 1.252 ladin yerleştirir (foliage sistemi, `Content/Lake/Foliage/FT_*`): kıyıdan 1.28 normalleşmiş yarıçapa kadar boş, uzaklaştıkça yoğun, oyuncuya 6000 cm'den yakınlarda yüksek poligon, uzakta düşük poligon, çarpışma yok. **FPS: 118.9, Frame 8.4 ms, GPU 5.9 ms**, Draws 257.
  - [x] **Kaya + zemin dokusu (2026-11-23):** `Tools/prepare_fab_textures.ps1` FBX'i kopyalar ve dokuları 2K'ya küçültür (`Saved/FabStaging`, git dışı); `Tools/ue_python/import_fab_assets.py` 3 kayayı (Nanite açık, `M_<ad>` materyalleri) `Content/Lake/Rocks/`a, Forest Floor dokularını `Content/Lake/Ground/`a alır. `M_LakeTerrain_Simple` Forest Floor'u dünya uzayında iki ölçekte karıştırır; `place_rocks()` 87 kayayı kıyıya, sığlığa ve ormana dağıtır. **FPS: ~118.6, Frame 8.4 ms** (orman + kaya + dokulu zemin). Kalan: ağaçlar çarpışmasız, oyuncu içinden geçer; Map Check'te kaya/su materyallerinde "usage flag" uyarısı var (görsel sorun yok).
  - [x] **Görsel tur 1 (2026-11-23):** arazi ağı 250 cm → 100 cm hücre (161k köşe, 320k üçgen), kıyı çizgisi artık düz ve temiz; kumsal ıslak koyu kumdan kuruya geçer, zemin dokusunun açık/koyu detayını taşır ve kıyıdan 35 cm yukarıda orman zeminine karışır (eskiden 70 cm, çok geniş sarı alan vardı); güneş (-30, 320) oyuncunun sol-önünde yan ışık (arkadan ışık parlaması yok); sis yoğunluğu 0.012 → 0.005, gökyüzü daha mavi. **FPS: Frame 8.74 ms (~114 FPS), GPU 6.6 ms**, Draws 256.
  - [x] **Görsel tur 2:** zemin dokusu çayır yeşiline çekildi (tint 0.82/1.0/0.62, taban 0.8, tepelerde 0.45), kum koyulaştı (0.27/0.23/0.16); uzak kıyılar artık beyaz değil. Sadece materyal değişti, FPS aynı kalır (ölçülmedi).
  - [ ] Hâlâ: su düz (dalga normali yok), iskele ve saz yok, atış testi.
  - [ ] `Lvl_Lake01`'i başlangıç haritası yap (`DefaultEngine.ini`), zemin dokusu + ağaç + kaya yerleşimi, iskele, saz.
- [ ] 1.4 Isırma, 1.5 Mücadele v1, 1.6 yakalama ekranı (aşağıdaki liste aynı).
- [ ] 1.3 Misina ve bekleme.
- [ ] 1.4 Isırma (görsel + ses + gamepad titreşimi).
- [ ] 1.5 Mücadele v1 (gerilim, drag, misina dayanımı, stamina).
- [ ] 1.6 Balığı sudan alma ve yakalama ekranı.
- [ ] Gamepad testi (Cast/Reel aksiyonları kurulurken).
- [ ] Skill / MCP kurulumu: şimdilik **atlandı** (isteğe bağlı, gerekirse sonra, kurmadan önce commit).

## Açık konular
- Gamepad henüz denenmedi (GDD: klavye+fare ve gamepad aynı eylemlerle). Enhanced Input aksiyonları kurulurken gamepad da test edilecek.
- `Generate Mesh Distance Fields` açık (varsayılanı kapalı). Lumen kapalıyken şimdilik gerekmiyor, bellek/mesh derleme maliyeti var. Gerçek göl sahnesinde FPS ölçülünce kapatılıp kapatılmayacağına karar verilecek.
- Editör açılışında bir kez "Missing PikeHunter Modules" penceresi çıktı (BuildId dosyalarda eşleşiyordu), **Yes** ile yeniden derlendi ve sorun gitti. Tekrar ederse sebep araştırılacak.
- Desktop'taki eski kopya (`C:\Users\devvee\Desktop\pike-hunter`) `pike-hunter-ESKI` olarak arşivlenecek, yeniden adlandırma Recep'te.
- Kurulu MSVC 14.50.35717 ile derleme başarılı, ATL / VS 2022 geçişi gerekmedi. İleride derleme hatası çıkarsa tekrar bakılır.
