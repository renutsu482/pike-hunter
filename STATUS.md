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
- [ ] Editörü yeniden açıp shader derlemesi bittikten sonra render ayarlarını doğrulama (Project Settings).
- [ ] Render ayarlarından sonra FPS'i yeniden ölçme. Önceki ölçüm: **68.67 FPS** (GTX 1660 Ti, ekranda `stat unit`). Karşılaştırma için ekran görüntüsü gerekir.
- [ ] Cursor workspace: `.code-workspace`, C/C++ + clangd eklentileri, `compile_commands.json`.
- [ ] İlk C++ derlemesinin başarılı olması.
- [ ] Uzak yedek repo ve Git LFS kotası kararı.

## Açık konular
- Kurulu MSVC **14.50.35717** UE'nin yasaklı listesinde. Derleme hatası olursa önce ATL + Windows SDK 22621 ekle. Olmazsa VS 2022 17.14 + 14.44 toolset'e geç.
- Desktop'taki eski kopya (`C:\Users\devvee\Desktop\pike-hunter`) `pike-hunter-ESKI` olarak arşivlenecek. 2026-11-22 itibarıyla klasör hâlâ eski adıyla duruyor, yeniden adlandırma Recep'te.

## Faz 0 "bitti sayılır" ölçütü (GDD)
Boş bir sahnede yürüyen/bakan karakter, 60 FPS, repo hazır.
