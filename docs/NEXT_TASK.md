# Görev 15.8: Dünya yakın çekim ekran görüntüsü aracı (pike.shots 3) + gerçek kaya regresyonu

## Bağlam
Kayaları gerçek (Poly Haven, CC0, fotogerçekçi) modellerle değiştirdim (`Tools/ue_python/import_real_rocks.py`): `FT_SM_Granite_Rock`, `FT_SM_Mossy_Rock_Formation`, `FT_SM_Nordic_Forest_Cluster_Rock_Small` artık `/Game/Lake/Rocks/*_Real` mesh'lerine bakıyor (isimler `Contains("SM_Granite_Rock")` eşleşmesi çalışsın diye korundu). Üç göl seviyesinde örnek sayıları aynı. **Görsel sonucu görebilmek için** oyun içi bir çekim aracına ihtiyacım var; bunu sen yaz.

## Hedef
1. **`pike.shots 3` — dünya yakın çekimleri** (`Fishing/StageShotTool.cpp`, mevcut `pike.shots 1/2` yapısını örnek al, aynı çıktı klasörü `PikeHunter/Saved/StageShots/`, rapor `report.txt`). Her göl haritasında (komut harita başına koşar, `-Map` ile) 1280x720 ve 1920x1080 olmak üzere şu sahneleri kaydet:
   - `w01_rock_close_a/b/c`: Sahnedeki **farklı 3 kaya foliage örneğine** (granite/mossy/cluster türünden birer tane, oyuncu başlangıcına en yakın örnekler) 2.5–4 m mesafeden, göz hizasında (1.7 m) bakan kamera. Kaya merkezine bak, yatay.
   - `w02_shore_ring`: Kıyı çizgisinde kayaların ve çakıl/odunun göründüğü, kamera göz hizasında kıyıya paralel bakış.
   - `w03_dock_close`: İskele yakın plan (tahta dokusu, kazık).
   - `w04_wide_lake`: Oyuncu başlangıcından göle geniş bakış (gökyüzü + su + karşı kıyı).
   - `w05_forest_edge`: Ağaç hattı/çimen/kamış yakın plan.
   - `w06_water_close`: Kıyı suyu yakın plan (sığ su, kum, taş).
   Kamerayı, oyuncu kontrol edilmeden (`APlayerCameraManager::SetViewTarget` veya mevcut stage tool'un kullandığı geçici kamera aktörü) yerleştir. Kaya örneklerini `AInstancedFoliageActor`'ın ISM bileşenlerinden bul (mesh adı `SM_*Rock*` içeren), zemini line trace ile bul.
   - Rapor satırı her çekim için: `ready=ok bytes=... note=...` (mevcut format).
2. **Kaya sorunları kontrol listesi:** çekimleri aldıktan sonra log'a şunları yaz (kaya başına): mesh adı, örnek ölçeği, mesh bounds, kamera mesafesi; ayrıca **kaya malzemesi derleme hatası / pembe-checker uyarısı** (`LogMaterial` veya `LogShaders` Error/Warning) var mı, kaç adet. Materyal "Used with Instanced Static Meshes" kullanımı eksikse log'da çıkar; çıkarsa rapor et (düzeltmeyi Python tarafında ben yaparım).
3. **Regresyon:** Yeni kayalarla mod 3 (Landed ~59.3–59.5 s, +21 coin +67 xp), mod 52, 74 (3 göl), 75 (3 göl) yeşil kalmalı. Kayaların boyutu/pivotu değiştiği için mod 74/75 sonuçlarını özellikle raporla (gerekirse proxy yarıçapı/ayarını düzelt: proxy kaya görünür boyutundan büyük olmasın, oyuncu üstüne çıkabilsin).
4. FPS: `Tools\measure_fps.ps1 -Lake lake_01` (ve lake_03, kayalı) önceki ~105 (ini yok) civarında kalsın; belirgin düşüş (>10 ms kare) varsa raporla (kaya üçgen sayıları 2–16 bin, LOD yok).

## Dokunulacak dosyalar
`Fishing/StageShotTool.cpp/.h` (ve gerekirse `FishingComponent.cpp` testleri). Python/asset dosyalarına ve `Content/` altına DOKUNMA (ben yönetiyorum).

## Kabul kriteri
- `Tools\capture_stage_shots.ps1 -Cmd "pike.shots 3" -Map /Game/Lake/Lvl_Lake01` (ve 02, 03) çalışır, `w01..w06` PNG'leri üretilir, rapor `ready=ok`.
- Materyal hatası sayısı log'da raporlanır.
- Regresyon (mod 3, 52, 74, 75) yeşil veya gerekçeli.
- Testler `GameUserSettings.ini`'ye yazdığı Pike bölümlerini iş bitince sil.

## Commit mesajı
`feat(tools): pike.shots 3 world close-up shots (rocks, shore, dock, forest, water) + real-rock regression (step 15.8)`

Bitince `docs/NEXT_TASK.md`'yi "Görev yok" yap, `STATUS.md`'ye 15.8 yaz.
