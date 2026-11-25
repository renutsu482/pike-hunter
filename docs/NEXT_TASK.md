# Görev 3.7b: Mod 23 hatası (LastLakeId BeginPlay'de ezildi) ve test sırası notları

## Sorun
3.7a'dan sonra `pike.fishing.autotest 22` ardından **ayrı süreçte** `pike.fishing.autotest 23` çalıştırılınca şu hata çıkıyor:
`AutoTest: LAKE PERSIST FAIL LastLakeId=lake_01 (want lake_02)`.
Sebep: `UPlayerProfileComponent::BeginPlay` içinde profil yüklendikten sonra `TryStartupLakeTravel()` false dönünce (autotest'te kapalı) `SyncLastLakeIdFromWorld()` çağrılıyor ve kayıttaki `lake_02`'yi mevcut harita gölü `lake_01` ile eziyor. Gerçek oyunda bu doğru (travel olmadıysa mevcut harita esas), ama **autotest'te** kayıttaki ham değeri görmek gerekiyor.

## Yapılacaklar
1. `PlayerProfileComponent.cpp` BeginPlay yükleme sonrası: **autotest aktifken** (`pike.fishing.autotest > 0`, aynı `IsAutoTestActive` mantığı, `!UE_BUILD_SHIPPING`) `SyncLastLakeIdFromWorld()` **çağrılmasın**. Mod 37'nin kendi içinde bu fonksiyonu **açıkça** çağırıp doğrulaması aynen çalışmaya devam eder. Gerçek oyun (autotest kapalı) davranışı **değişmez**.
2. **Doğrula:** `22` sonra **hemen** `23` (aralarına başka mod koşma; her autotest `AutoTest_Profile` slotunu siler, yalnız 10, 12, 15, 21, 23, 33, 35 hariç) → `LAKE PERSIST OK`. Aynı şekilde `34` → `35`, `11` → `12`, `14` → `15`, `9` → `10`, `20` → `21`, `32` → `33` çiftlerini **art arda** koş ve hepsinin geçtiğini göster. Ardından 37 (Lvl_Lake01, Lvl_Lake02, Lvl_Lake03'ün **üçünde**), 38 (`Lvl_Lake02`), 39 (`Lvl_Lake03`), 3, 8, 13, 16–19, 24–31, 36 koşulsun.
3. `docs/HEADLESS_TEST.md`'ye kısa bir bölüm ekle: "Kalıcılık çiftleri art arda koşulmalı (22→23, 34→35, ...); araya başka mod girerse slot silinir ve ikinci mod yanlış hata verir." ve tüm çiftlerin listesi.

## Dokunulacak dosyalar
`Progression/PlayerProfileComponent.cpp` (yalnız BeginPlay'deki koşul), gerekirse `Fishing/FishingComponent.cpp` (yalnız eğer bir test, sync'in autotest'te kapalı olmasına bağlıysa), `docs/HEADLESS_TEST.md`.
Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`.

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Tüm çiftler art arda geçer; 37/38/39 doğru haritalarda geçer; mod 3 `Landed 39.0 sn` / `+21 coins +67 xp`.
3. `docs/HEADLESS_TEST.md` güncel. Gerçek `Profile.sav` oluşmadı.

## Commit mesajı
`fix(lakes): do not overwrite LastLakeId from the map during autotests (step 3.7b)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
