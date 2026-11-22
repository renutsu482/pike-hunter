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

## Sıradaki (Faz 1 öncesi)
- [ ] Faz 1 planını yap (GDD Faz 1: 1 göl, kıyıdan balıkçılık, 1 tür turna, su, gökyüzü, atış, misina, ısırma, mücadele simülasyonu v1, yakalama ekranı; server-authoritative sınıf yapısı).
- [ ] Skill / MCP kurulumu (isteğe bağlı, Faz 0'dan sonra). Kurmadan önce commit, her SKILL.md kurmadan önce okunur.

## Açık konular
- Gamepad henüz denenmedi (GDD: klavye+fare ve gamepad aynı eylemlerle). Enhanced Input aksiyonları kurulurken gamepad da test edilecek.
- `Generate Mesh Distance Fields` açık (varsayılanı kapalı). Lumen kapalıyken şimdilik gerekmiyor, bellek/mesh derleme maliyeti var. Gerçek göl sahnesinde FPS ölçülünce kapatılıp kapatılmayacağına karar verilecek.
- Editör açılışında bir kez "Missing PikeHunter Modules" penceresi çıktı (BuildId dosyalarda eşleşiyordu), **Yes** ile yeniden derlendi ve sorun gitti. Tekrar ederse sebep araştırılacak.
- Desktop'taki eski kopya (`C:\Users\devvee\Desktop\pike-hunter`) `pike-hunter-ESKI` olarak arşivlenecek, yeniden adlandırma Recep'te.
- Kurulu MSVC 14.50.35717 ile derleme başarılı, ATL / VS 2022 geçişi gerekmedi. İleride derleme hatası çıkarsa tekrar bakılır.
