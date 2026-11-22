# STATUS: Pike Hunter

Son güncelleme: 2026-11-22
**Mevcut faz: Faz 0 (Hazırlık ve öğrenme)**

## Yapıldı
- UE 5.8.4 kurulu (`D:\UnrealEngine\UE_5.8`), sürüm sabit.
- Visual Studio 2026 Community kurulu.
- Proje oluşturuldu (`D:\pike-hunter\PikeHunter\`, First Person C++ şablonu).
- Git + Git LFS kurulu, `.gitignore` ve `.gitattributes` hazır.
- Render baseline ayarları: GI = None, yansıma = Screen Space, Virtual Shadow Maps / ray tracing / path tracing / Substrate kapalı, **Nanite açık**.
- `AGENTS.md` ve `PIKE_HUNTER_GDD.md` güncel.

## Kaldı (Faz 0)
- [x] Editör yeniden açıldı, Project Settings → Rendering doğrulandı (ekran görüntüleriyle): GI None, Reflections Screen Space, Shadow Maps (VSM kapalı), HW Ray Tracing / RT Proxies / Path Tracing / MegaLights / Substrate kapalı, Nanite açık.
- [x] Render ayarlarından sonra FPS yeniden ölçüldü (PIE, Lvl_FirstPerson). Önceki: 68.67 FPS. Şimdi: **118.88 FPS**, Frame 8.41 ms, Game 7.24 ms, Draw 5.58 ms, GPU 7.14 ms, VRAM 2.12/5.08 GB, Draws 201, Prims 192K. Not: RenderRes %86.1 (1315x750) ve kamera sadece gökyüzüne bakıyordu, o yüzden iki ölçüm birebir aynı koşulda olmayabilir. Hedef (60 FPS = 16.6 ms) rahat geçiliyor.
- [x] Cursor workspace tamam. `PikeHunter.code-workspace` UE'den üretildi (Tools → Generate Visual Studio Code Project) ve Cursor'da açıldı. C/C++ (Anysphere, clangd içerir) ve C# eklentileri kurulu. `PikeHunter/compile_commands.json` = UE'nin `.vscode/compileCommands_PikeHunter.json` kopyası (gitignore'da). Kök sebep düzeltmesi: UE'nin veritabanında C++ standardı yok, clangd C++14'e düşüp sahte hatalar veriyordu. `PikeHunter/.clangd` ile `/std:c++20` eklendi. `clangd --check`: 4 kaynak dosyada 0 hata (önce 23). `.code-workspace` ve `.ignore` `.gitignore`'a eklendi. Not: UE editörü "Generate Visual Studio Code Project" ile `compile_commands.json`'u değiştirmez ama `.vscode/compileCommands_*.json` yenilenirse kopya eskiyebilir, yeni modül/dosya eklenince kopyalanması gerekir.
- [ ] İlk C++ derlemesinin başarılı olması. Kanıt: `Binaries/Win64/UnrealEditor-PikeHunter.dll` mevcut (2026-11-22 21:58), proje PIE'de çalışıyor. Cursor'dan Ctrl+Shift+B ile (editör kapalıyken) ayrıca doğrulanacak.
- [ ] Uzak yedek repo ve Git LFS kotası kararı.

## Açık konular
- Kurulu MSVC **14.50.35717** UE'nin yasaklı listesinde. Derleme hatası olursa önce ATL + Windows SDK 22621 ekle. Olmazsa VS 2022 17.14 + 14.44 toolset'e geç.
- Cursor'da C/C++ (Anysphere, clangd içerir) ve C# eklentileri kuruldu. `UBT -Mode=GenerateClangDatabase` varsayılan olarak `-Compiler=Clang` kullanır, ama VS'in `VC\Tools\Llvm\x64\bin` klasöründe sadece `clang-format` ve `clang-tidy` var, **`clang-cl.exe` yok** (ayrıca `C:\Program Files\LLVM` ve `LLVM_PATH` de yok). Bu yüzden `UBT -Mode=GenerateClangDatabase` çalışmaz, onun yerine UE'nin VS Code veritabanı + `.clangd` kullanılıyor (çözüldü). Ayrıca `Engine\Build\BatchFiles\RunUBT.bat` yok, sadece `Build.bat` ve `RunUBT.sh` var.
- Desktop'taki eski kopya (`C:\Users\devvee\Desktop\pike-hunter`) `pike-hunter-ESKI` olarak arşivlenecek. 2026-11-22 itibarıyla klasör hâlâ eski adıyla duruyor, yeniden adlandırma Recep'te.

- `Generate Mesh Distance Fields` açık (varsayılanı kapalı). Lumen kapalıyken şimdilik gerekmiyor, bellek/mesh derleme maliyeti var. FPS ölçümünden sonra kapatılıp kapatılmayacağına karar verilecek.

## Faz 0 "bitti sayılır" ölçütü (GDD)
Boş bir sahnede yürüyen/bakan karakter, 60 FPS, repo hazır.
