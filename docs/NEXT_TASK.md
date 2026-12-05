# Görev 15.5: Lake01 `underwater` ihlali (bot) — kurtarma noktası bozuk, düşme nedeni bulunmalı

## Bulgu (Claude, 15.4 sonrası bağımsız doğrulama, 18:19 koşusu)
`Tools\run_autotests.ps1 -Modes 75 -Map /Game/Lake/Lvl_Lake01` -> **PLAYBOT FAIL 8 violations [underwater]** (Cursor 15.4 raporu "0 violations" demişti; koşu tekrar üretilebilir değil veya yalnızca farklı koşuda geçti).
Log: `PikeHunter/Saved/Logs/mode75.copy.log`:
- Oyuncu `(≈20000..20800, ≈-3400..-4200)` bölgesinde `Z=-161` (waterZ=-10) -> suyun 150 cm altında.
- `Void/underwater recover: from (20784,-3479,-161) -> (20034,-3801,1048)` tekrar tekrar; her seferinde oyuncu 1044'ten düşüp `Z≈-914`'e iniyor (**altında zemin yok**) ve döngü sürüyor (cooldown 2 sn).
- Yani `LastSafeGroundLocation` (`PikeHunterCharacter.cpp` `TryRecoverFromVoidOrUnderwater`, ~837) Z≈1044 gibi geçersiz/geçici bir yer kaydetmiş: `IsMovingOnGround()` iken kaydedilen nokta gerçek, kalıcı zemin değil (başka bir actor'un üstü? geçici proxy? çok yüksek bir kaya/dağ tepesi?) ve oradan inen oyuncu bir boşluğa/derin suya düşüyor.

## Hedef
1. **Neden:** `LastSafeGroundLocation` kaydedildiği anda `Move->CurrentFloor.HitResult` (actor adı, component, mesh, normal) ve konumu logla (Warning, bir kerelik). Lake01 mod 75'te hangi actor'un üstünde Z≈1044 güvenli sayılıyor, neden altı boşluk (-914)? Gerçek bir level/terrain boşluğu ise (boşluk = oyuncu orada düşebilir) ve görünür dünyada böyle bir yer yoksa, kaynağını bul.
2. **Güvenli nokta kuralı:** Kaydedilen güvenli nokta şunları sağlamalı: zeminde, zemin `WalkableSlope`, `Z` aralığı göl zeminine yakın (ör. `WaterZ-40 .. WaterZ+600`), altında 2000 cm içinde başka zemin var (aşağı line trace ile doğrula), ve su derinliği <= ~100 cm. Sağlamayan bir nokta saklanmasın. Kurtarma noktası yoksa `PlayerStart` / en yakın iskele.
3. **Kurtarma döngüsü yok:** 3 kez art arda kurtarma olursa PlayerStart'a ışınla; bir kez ışınlandıktan sonra oyuncu hala altındaysa tekrar PlayerStart.
4. Bot testi (mod 75) Lake01'de **3 kez art arda** 0 violation; Lake02 ve Lake03 de 0 violation. Koşular arası farkı (seed/zamanlama) raporla. Başarısız olursa nedenini yaz, "yeşil" deme.
5. Oyuncunun gerçekten (bot dışında) Lake01'de bu bölgeye yürüyerek ulaşıp ulaşamadığını incele: ulaşıyorsa su/kıyı bariyeri veya yumuşak sınır (wading limit) gerekir; bir oyun-içi çözüm ekle (örn. derin suya girince yürüyüş engellenir veya hafif geri itme; yüzme yok).
6. Regresyon: mod 3 (Landed ~59.3 s, +21 coin +67 xp), mod 74 üç gölde, 61–73 yeşil.

## Dokunulacak dosyalar
`PikeHunterCharacter.cpp/.h`, `PikeHunterGameMode.cpp` (gerekirse), `Fishing/FishingComponent.cpp` (bot/invariant).
Python/asset dosyalarına DOKUNMA.

## Kabul kriteri
- Mod 75: Lake01 x3 + Lake02 + Lake03 = 0 violation (log satırlarını yapıştır).
- Kurtarma logları artık döngüye girmiyor; güvenli nokta log'u geçerli zemin gösteriyor.
- Regresyon yeşil.

## Commit mesajı
`fix(gameplay): valid safe-ground recovery, no void/underwater loops, lake01 bot clean (step 15.5)`

Bitince `docs/NEXT_TASK.md`'yi "Görev yok" yap, `STATUS.md`'ye 15.5 yaz.
