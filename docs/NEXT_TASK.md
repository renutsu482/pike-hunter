# Görev 15.4: Kaya hayalet duvarı + bot bulguları (stuck_charge / stuck_flight / voidfall / underwater)

## Teşhis (Claude, kanıtlı)
Kayalara engel olan şey kaya mesh'i değil. `PikeHunterGameMode.cpp` -> `EnsureRockFoliageBlocksPawns()` her kaya foliage örneği için **gizli, BlockAll bir Cube proxy** (`RockCollisionProxy`, runtime `StaticMeshActor_N`) spawn ediyor. Boyut: `Radius = clamp(SphereR*Scale*0.55, 140, 450)`, `CubeScale = Radius*2/100` yani **en az 280 cm, en çok 900 cm kenarlı düz küp**, ground+Radius merkezli. Küp kayadan büyük ve dikey duvarlı → oyuncu kayaya yaklaşınca görünmez duvara çarpıyor, üstüne çıkamıyor. (Mesh collision düzeltmesi bu yüzden etkisiz kaldı: aynı boşluk 94.9.)

## Hedef
1. **Kaya proxy'lerini kaldır/yenile.** Cube proxy'leri sil. Yerine ya (a) kaya mesh'inin kendi basit collision'ı (convex, UCX/ tek hull) ya da (b) kaya gerçek bounds'una (GetBounds BoxExtent, scale ile) **uyan basık bir elipsoid/sphere proxy** (`/Engine/BasicShapes/Sphere`, Z ekseni ~0.45–0.6 ile basık, yarıçap = gerçek kaya yarıçapı*0.8, alt kısmı zemine gömülü) koy. Kural: kaya yüksekliği ≤ ~220 cm ise oyuncu yamaçtan/atlayarak üstüne **çıkabilmeli**; yüksek kayalarda duvar gibi dik olmamalı. Proxy asla kayanın görünür boyutundan büyük olmasın (min 140 clamp'ini kaldır).
2. **Karakterin kaya tırmanma yeteneği:** gerekirse `ApplyAnglerMovementDefaults`te `SetWalkableFloorAngle(55)` ve `MaxStepHeight` (≥ 55) ayarla; zıplamayla 120 cm'e çıkılabildiğini koru.
3. **Mod 74 (ROCKCLIMB) 3 gölde yeşil:** `minGap <= 20` ve (`onTop` veya pass-over). `Tools\run_autotests.ps1 -Modes 74` ile üç göl için de koş, ayrı ayrı sonuçları raporla.
4. **PLAYBOT (mod 75) bulgularını düzelt, gerçek oyun kodunda:**
   - `stuck_charge` (Charging 32–51 sn takılıyor): Charge sırasında menü açılırsa / bırakma (release) kaybolursa / pencere odağı değişirse Charging **iptal edilmeli** (menü açıldığında `CancelCharge`, ayrıca max charge zaman aşımı → otomatik fırlat veya iptal). Bot case 19 menüyü charge sırasında açıyor; bunun gerçek oyuncuda da olabileceğini varsay.
   - `stuck_flight` (LureInFlight 31 sn): uçuş süre aşımı (`HandleFlightTimeExpired`) her koşulda tetiklenmeli (oyuncu yüksekte z≈667, lure bir engele takılırsa, dünya dışı vs.). Zamanlayıcı yoksa ekle: uçuş > 8 sn → lure'ü zorla suya/kıyıya düşür veya iptal edip Idle'a dön.
   - `voidfall` / `underwater`: bot raporundaki konumları logla (hangi koordinat, hangi göl), oyuncu `Z < water-150` olursa güvenli son zemin noktasına geri ışınla (zemin/rıhtım). Neden düştüğünü (zemin boşluğu / wading bariyeri) bulursan düzelt.
5. Mod 75'i 3 gölde koş; hedef **0 ihlal**. Kalan ihlalleri nedenleriyle raporla (gerçek bug mı bot kusuru mu).
6. Regresyon: mod 3, 51–59, 61–73 yeşil kalmalı. FPS bozulmamalı.

## Dokunulacak dosyalar
`PikeHunterGameMode.cpp/.h`, `PikeHunterCharacter.cpp` (movement defaults), `Fishing/FishingComponent.cpp` (charge/flight/bot/test 74), gerekirse `Fishing/Lure*.cpp`.
Python/asset dosyalarına DOKUNMA (ben yönetiyorum).

## Kabul kriteri
- Mod 74: 3 gölde PASS (log satırlarını yapıştır).
- Mod 75: 0 ihlal 3 gölde (veya kalanlar gerekçeli).
- Mod 3 baseline (Landed ~59.3–59.5 s, +21 coin +67 xp) bozulmadı; 51–73 yeşil.
- `RockCollisionProxy` küp kalmadı.

## Commit mesajı
`fix(world,gameplay): remove oversized rock cube proxies, climbable rocks, cancel stuck charge/flight, void/underwater recovery (step 15.4)`

Not: Test/derleme UnrealEditor süreçlerini öldürür. Bitince `docs/NEXT_TASK.md`'yi "Görev yok" yap, `STATUS.md`'ye 15.4 yaz.
