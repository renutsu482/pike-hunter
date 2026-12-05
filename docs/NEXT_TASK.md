# Görev 15.1 — Makara elle dönsün, kıyıda balık hemen gelmesin, koşma düzelsin

Recep oynarken bulduğu mantık hataları. Üçü de `FishingComponent` / `PikeHunterCharacter` / `RodBendComponent` tarafında; hepsini bu görevde yap. Her biri için **önce testi yaz (kırmızı), sonra düzelt (yeşil)**.

## A) Makara kendiliğinden dönüyor → elle dönsün
Sorun: `UpdateReelSpinVisuals` (FishingComponent.cpp ~2121) atış sırasında (LureInFlight) ve balık misina çekerken (Running / pay-out) tüm makarayı + kolu kendiliğinden döndürüyor. Gerçek olta makarasında **kol (handle) sadece oyuncu çevirince döner**; atışta ve balık çekerken sadece **bobin (spool)** döner, kol durur.

Mesh'leri ben böldüm (`Tools/ue_python/build_rod_segments.py`, commit'e dahil, `Content/Fishing/Visuals/`):
- `SM_Rod_ReelSpool` = bobin + misina katmanı (merkez = spool ekseni, Reel soketinin tam orijini, eksen local Y).
- `SM_Rod_ReelCrank` = YALNIZ kol: altın yıldız + kol + sap (merkez = kol ekseni; Reel soketine göre **(-1.6, 0, -1.9) cm** ofsetle bağla, eksen local Y). Artık spool içermiyor.

Yapılacaklar (`RodBendComponent.cpp/.h`, `FishingComponent.cpp`):
1. `RodBendComponent`: yeni `SpoolMesh` bileşeni (SM_Rod_ReelSpool, Reel soketi) ve `CrankMesh`'i ofsetli bağla. İki ayrı açı: `HandleAngleDeg` (kol), `SpoolAngleDeg` (bobin). `SetReelSpin` yerine iki API: `SetHandleSpin(degPerSec)` ve `SetSpoolSpin(degPerSec)`.
2. **Kol (handle) sadece oyuncu makara girdisi basılıyken döner** (`bReelHeld`, hem Fighting hem LureInWater/toplama sırasında; toplama nerede işleniyorsa onu bul). Kalkış hafif ivmeli (~0.12 sn), bırakınca ~0.2 sn sürtünmeyle durur. Atışta, bekleme, balık misina çekerken, boştayken **kol ASLA kendiliğinden dönmez**.
3. **Bobin**: kol dönerken `kol hızı × 5.3` (dişli oranı); serbest bobin durumunda (atış uçuşu, `bLineOutHeld`, balık koşusu/pay-out) gerçek misina çıkış hızına göre döner (kol durur). Hiçbir şey yokken durur. Bobin dönüş hızı üst sınırı 2400 °/sn (görsel kareler arası atlamasın diye).
4. Üçüncü şahıs (TP) ve birinci şahıs (FP) ikisi de aynı kuralı izlesin. Replike edilen durumdan (uzak oyuncu) hesaplanıyorsa aynı mantık.
5. Mod 65 (REELCRANK) testi bu davranışa göre güncellensin: (a) atışta kol açısı değişmez (<2°), bobin değişir; (b) reel basılıyken kol >90° döner; (c) bırakınca ≤0.5 sn'de durur; (d) balık koşusunda (basmadan) kol sabit, bobin döner.

## B) Kıyıya atınca hemen balık geliyor → mantıklı ısırık
Sorun: `HandleLureEnteredWater` → `ScheduleBite` yemin nerede olduğuna bakmadan 4–12 sn'de ısırtıyor. Kıyıya (sığ, kıyı çizgisine yakın) atınca da balık hemen geliyor.

Yapılacaklar:
1. Yem suya girince **yer kalitesi** hesapla: `DepthCm` (yem altındaki zemine aşağı iz sür; su yüzeyi Z − zemin Z) ve `ShoreDistanceCm` (yemin su kenarına en yakın uzaklığı: 16 yönde 1200 cm'e kadar örnekle, su bittiği yere bak; ya da göl veri yapısında kıyı varsa onu kullan).
2. Kurallar (sabitleri `FishingRodData`/sabit olarak tanımla, `UPROPERTY` yap):
   - `DepthCm < 50` veya yem karaya/çok sığa değdi → **ısırık planlanmaz** (HUD'da kısa ipucu: "Too shallow — cast farther"; yerelleştirilebilir NSLOCTEXT; Türkçe çevirisini de ekle, `Tools/gather_localization.ps1` hattı).
   - `ShoreDistanceCm < 400` veya `DepthCm < 120` → bekleme süresi ×3, sadece küçük türler (≤ 40 cm; `SelectSpeciesForBite` ağırlıklarında büyük/trofe türleri 0).
   - Normal derin açık su → mevcut davranış (mod 3 aynı kalsın: sabit atış ~14.5 m derin su).
   - Suya girdikten sonraki ilk **3.5 sn** hiç ısırık olmasın (yem yerleşsin).
3. Toplarken (yem hareket ediyorsa) kıyıya yaklaştıkça (ShoreDistance < 300) ısırık ihtimali düşsün: ısırık zamanlayıcısı varsa ona ×(1..2.5) çarpan.
4. Yeni test **mod 71 SHOREBITE**: sığ (30 cm) → ısırık planlanmadı; kıyıya yakın (100 cm derinlik) → bekleme ≥ 3×taban ve seçilen tür ≤ 40 cm (30 örnek); derin açık su → bekleme taban aralığında. `AutoTest: SHOREBITE OK`.

## C) Koşma çok yavaş
Sorun: 14.4'te `MaxWalkSpeed` 340'a düşürdüm; eskiden (kodda ayar yokken) motor varsayılanı 600 idi, oyuncu "daha yavaş" diyor.
1. `ApplyAnglerMovementDefaults` (PikeHunterCharacter.cpp:144): yürüme `MaxWalkSpeed = 520`, `MaxAcceleration = 1800`, `BrakingDecelerationWalking = 2000`, `GroundFriction = 8`, `JumpZVelocity = 420`.
2. **Koşma (Shift basılı)**: `MaxWalkSpeed = 820`; sadece ileri/yan hareket ediyorken, balık tutma durumu `Idle` iken (atış/mücadele/ısırık sırasında yürüme hızına dön). Basılı tutuldukça devam, bırakınca yürüme. Girdi: Shift (klavye), gamepad'de sol çubuk tıkı (L3). Yeni Enhanced Input action'ı gerekiyorsa kod ile (`UInputAction` oluşturma ya da `BindKey`) çöz; mevcut input mapping'e dokunma riskliyse `PlayerInputComponent->BindKey(EKeys::LeftShift, IE_Pressed/Released)` yeterli.
3. Koşarken kamera hafif FOV artışı (+6°, 0.2 sn yumuşak) ve bob frekansı artışı (mevcut `UpdateCameraWalkFeel` içinde; ayak sesi aralığı hıza göre kısalsın — mod 66 uyumlu kalsın).
4. Mod 66 (WALKFEEL) güncel: yürüme hızı ≥ 480 cm/sn'ye ulaşır, koşma ≥ 760 cm/sn, atış sırasında koşma kapalı; hâlâ OK.

## Dokunulacak dosyalar
`Fishing/RodBendComponent.cpp/.h`, `Fishing/FishingComponent.cpp/.h`, `Fishing/FishingRodData.h` (yeni sabitler), `PikeHunterCharacter.cpp/.h`, `Fishing/CatchEffects` (ipucu gerekiyorsa), `Config/Localization` TR çevirileri. Mesh/Content'e dokunma (hazır).

## Kabul kriteri
- Derleme hatasız (editör kapalı). Mod 65, 66, 71 OK; mod 3 (`Landed ~59.3–59.5 sn`, +21 coin, +67 xp) aynı; 53, 61, 63, 64, 67, 69, 70 yeşil.
- Atışta ve misina çekerken kol **kendiliğinden** dönmüyor (test kanıtı).
- Kıyıya sığ atışta ısırık yok/çok geç ve küçük balık.

## Commit mesajı
`fix(gameplay): handle only turns when reeling (spool free-spins), shallow/shore bite logic, faster walk + sprint (step 15.1)`

Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>
