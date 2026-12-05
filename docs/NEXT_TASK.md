# Görev 15.6: (A) CALMAUDIO mod 64 düzelt, (B) menüleri modern/okunur yap

İki ayrı bölüm, **iki ayrı commit**. Önce A sonra B.

## A) Mod 64 CALMAUDIO (kırık)
Bağımsız koşu: `Tools\run_autotests.ps1 -Modes 64 -Map /Game/Lake/Lvl_Lake01` -> `CALMAUDIO FAIL far probe still close dist=0` (far nokta Y=-7600, hala "su" içinde sayılıyor).
Neden: `UPikeAudioSubsystem::GetDistanceToWaterCm` (PikeAudioSubsystem.cpp ~756) `AFishingWater` actor'unun **AABB**'sine mesafe ölçüyor; Water plugin göllerinden sonra bu kutu çok büyük (tüm haritayı kaplıyor), dolayısıyla kıyıdan uzakta bile mesafe 0 çıkıyor. Bu **gerçek bir oyun hatası**: uzak iç bölgede de dalga sesi çalar.
Yap:
- `GetDistanceToWaterCm`'i gerçek kıyı çizgisine göre yap: `AWaterBody` (Water plugin) varsa `GetWaterBodyComponent()->FindClosestPointOnWaterBodyToLocation`/`GetWaterBodyZ`/spline mesafesi ile; yoksa dikey iz sürme (visibility trace ile zeminin su yüzeyi altında kalıp kalmadığını örnekleme, 8 yönde 100 m'ye kadar basit tarama) ile en yakın su mesafesini bul. Performans: çağrı sıklığı düşük (ambience update) → 0.5 sn cache.
- Mod 64: yakın 60 sn >=3 dalga, uzak (>=7000 cm kıyıdan) 60 sn 0 dalga, `CALMAUDIO OK`. Uzak nokta testte oyuncunun gerçekten karada ve kıyıdan >70 m olduğu bir noktadan seçilsin (gerekirse spawn'dan -Y yerine kıyıdan uzak tarayarak bul).
- Tüm 3 göl için koş (`-Map Lvl_Lake01/02/03`, LakeIdOverride varsa kullan).
Commit: `fix(audio): water distance from real shoreline, calm audio test green (step 15.6a)`

## B) Menü modernizasyonu (Recep: "daha modern, kullanıcıların anlayabileceği")
Mevcut durum ekran görüntüleri: `PikeHunter/Saved/StageShots/m01..m11` (`Tools\capture_stage_shots.ps1 -Cmd "pike.lang tr,pike.shots 2" -Map /Game/Menu/Lvl_MainMenu`). Sorunlar: ana menü sol üstte küçük bir kutuya sıkışmış, başlık piksel (pixel) fontla ve küçük, düğmeler küçük, Ayarlar paneli küçük ve satır sayısı uzun/kaydırmalı, ses ayarı satırları sade metin.
Hedef (UMG yerine mevcut Slate/`MainMenuWidget.cpp` yapısını koru):
1. **Ana menü:** Sol tarafta **tam yükseklik, yarı saydam koyu degrade panel** (genişlik ~%30, sahne görünür kalsın). Üstte büyük, temiz, modern bir başlık (pixel font yerine engine'deki Roboto Bold; harf aralığı hafif, boyut >=54 px @1080p), altında tek satır slogan. Düğmeler **büyük** (yükseklik >=56 px, yazı >=26 px), ikonlu, net hover/focus durumu (sol vurgu çubuğu + parlak arka plan), klavye ve gamepad ile gezinme çalışmalı. "Devam" birincil (vurgulu), diğerleri ikincil. Alt solda oyuncu seviye/son göl kartı, alt sağda sürüm.
2. **Ayarlar:** Ekranın ortasında **geniş (>=%55 genişlik, >=%70 yükseklik)** panel; sol dikey sekmeler (Grafik / Ses / Dil / Kontroller varsa) + sağda satırlar. Her satır: sol açıklama, sağda `◀ değer ▶`; ses satırları **kaydırma çubuğu** (slider) + yüzde. Satır yüksekliği >=48 px, yazı >=22 px. En altta sabit "Geri" ve "Uygula/Kaydet" düğmeleri (kaydırma alanın dışında).
3. **Oyun içi Tab / duraklat menüsü** (`InventoryComponent.cpp` ~712 civarı + ilgili widget): aynı görsel dil (koyu cam panel, büyük okunur başlıklar, sekmeler, net seçili durum). Envanter/dükkan/başarım sekmeleri düzgün hizalı, taşma yok.
4. Çok oyunculu / lobi / oda listesi ekranları aynı stile uysun (düğme boyutu, panel, başlık).
5. TR + EN uzun metin taşması olmasın (en az 1280x720'de test), minFont >= 18.
6. Test: `pike.shots 2` raporu `ui=uiOK bounds=0 minFont>=18` tüm 11 çekimde; ek olarak TR ve EN için m01, m03 çekimlerini kaydet. Oyun içi menü için mevcut menü çekim aracı varsa (mod 59/60 vb.) onu da koş.
7. Regresyon: mod 3, 51–60, 69 (yerelleştirme), 61–73 yeşil.

## Dokunulacak dosyalar
A: `Audio/PikeAudioSubsystem.cpp/.h`, `Fishing/FishingComponent.cpp` (test 64).
B: `Menu/MainMenuWidget.cpp/.h`, `Menu/MainMenuPlayerController.cpp`, `Equipment/InventoryComponent.cpp` + ilgili widget dosyaları, yerelleştirme tablosu (`PikeLanguageSettings.cpp` / metin tablosu).
Python/asset dosyalarına DOKUNMA.

## Kabul kriteri
- Mod 64 `CALMAUDIO OK` (3 göl).
- Menü çekimleri (`m01..m11`) modern görünüm: tam yükseklik sol panel, büyük başlık/düğmeler, geniş ayarlar paneli, slider'lar. Çekimleri `PikeHunter/Saved/StageShots/` altında bırak; ben bakacağım.
- Regresyon yeşil, mod 3 baseline bozulmadı.
- Testler `GameUserSettings.ini`'ye yazdığı `[Pike.Language]`, `[Pike.Graphics]`, `[ScalabilityGroups]` bölümlerini iş bitince **sil** (Recep'in kayıtlı ayarlarını bozmasın).

## Commit mesajı (B)
`feat(ui): modern full-height main menu, wide settings with sliders, restyled in-game menu (step 15.6b)`

Bitince `docs/NEXT_TASK.md`'yi "Görev yok" yap, `STATUS.md`'ye 15.6 yaz.
