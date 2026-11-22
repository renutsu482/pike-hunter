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
  - [ ] Editör işleri (Recep): `Content/Fishing/` klasörü, `DA_BasicRod`, `BP_Lure` (küre mesh), `IA_Cast`, `IA_Reel`, `IMC_Default` eşlemeleri (fare + gamepad), `BP_FirstPersonCharacter` bağlamaları.
  - [ ] Play testi: basılı tut → "Cast power" yazısı, bırak → yem fırlar, R → geri çeker. Gamepad: sağ tetik / ters yüz tuşu.
  - Bilinen sınırlar: yem yere inince tekrar atmak için önce R ile toplamak gerekiyor (durum LureLanded). `ChargeStartServerTime` `float` (uzun oturumda hassasiyet kaybı olabilir, gerekirse `double`). Yeni dosyalar için `compile_commands.json` kopyası yenilenecek (UE'de Tools → Generate Visual Studio Code Project, sonra kopyala).
- [ ] 1.2 Su yüzeyi (yem suya düşsün, FPS ölç).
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
