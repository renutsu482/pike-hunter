# Görev 3.4a: Tür 4 ve 5 (sazan, yayın) + doğal yemler

## Hedef
Tür sayısını 5'e çıkar: **sazan (carp)** ve **yayın (catfish)**. Bu türler yapay yemlere (kaşık/jerk/swim) neredeyse hiç ilgi göstermez; **doğal yemler** (solucan, boilie, ölü balık) yeni Lure öğeleri olarak mağazaya girer. Veri tabanlı, C++ ve başsız test. Asset / .ini / input değişikliği yok. (Leader / çelik tel kategorisi **sonraki görev 3.4b**, bu görevde yapma.)

## Tasarım (verildi, değiştirme)
1. **`UFishSpeciesCatalog` varsayılanlarına 2 tür ekle** (`FishSpeciesCatalog.cpp`; mevcut 3 türün hiçbir sayısını değiştirme):
   - `carp` ("Common Carp"): 30–110 cm, `SizeSkew` 2.0, `WeightCoefficient` 0.000020 (100 cm ≈ 20 kg), `PricePerKg` 12, `BaseXp` 24, `XpPerCm` 0.6, `RestPullKg` 1.6, `RunPullKg` 8, `HeadShakePullKg` 9.5, rest 2–4 sn, run 4–7 sn, `HeadShakeChancePerRun` 0.2, `StaminaDrainRunPerSec` 0.025, `PullStaminaFloor` 0.8. Aktivite: Day 1.0 / Twilight 1.3 / Night 0.8; hava: clear 1.1, cloudy 1.0, rain 0.9, fog 0.9.
   - `catfish` ("Wels Catfish"): 70–250 cm, `SizeSkew` 2.6, `WeightCoefficient` 0.0000040 (200 cm ≈ 32 kg), `PricePerKg` 6, `BaseXp` 40, `XpPerCm` 0.5, `RestPullKg` 2.5, `RunPullKg` 18, `HeadShakePullKg` 22, rest 2–3 sn, run 4–8 sn, `HeadShakeChancePerRun` 0.3, `StaminaDrainRunPerSec` 0.02, `PullStaminaFloor` 0.85. Aktivite: Day 0.3 / Twilight 1.2 / Night 1.8; hava: clear 0.9, cloudy 1.0, rain 1.3, fog 1.1.
   - `UFishData::BaseSpawnWeight` 1.0 (ikisi de).
2. **Göl tabloları** (`LakeCatalog.cpp`): `lake_01`'e carp 0.5 (catfish yok); `lake_02`'ye carp 1.0, catfish 0.25; `lake_03`'e carp 0.8, catfish 1.2 (perch yok kalmaya devam). Mevcut türlerin ağırlıkları aynı kalsın.
3. **Yem ilgisi:** `SpeciesAttraction` eksik anahtar = 1.0 olduğu için **mevcut 3 yemin tablosuna carp ve catfish'i açıkça ekle** (yoksa her yem sazanı/yayını tam çeker): `lure_spoon` carp 0.1 / catfish 0.05; `lure_jerkbait` carp 0.1 / catfish 0.1; `lure_swimbait` carp 0.1 / catfish 0.4. Mevcut pike/perch/zander değerlerini değiştirme.
4. **3 yeni doğal yem (Lure kategorisi, `UEquipmentCatalog` varsayılanlarına)**, mevcut item alanlarını (fiyat/seviye/istatistik) kullan:
   - `bait_worm` "Worm Rig": Lv 2, 80 coin; perch 1.8, carp 1.3, zander 0.7, pike 0.15, catfish 0.4; `BiteWaitMultiplier` 0.9.
   - `bait_boilie` "Carp Boilie": Lv 4, 140 coin; carp 3.0, perch 0.1, pike 0.03, zander 0.05, catfish 0.4; `BiteWaitMultiplier` 1.25 (sazan geç ısırır), `SizeBias` 0.1.
   - `bait_deadfish` "Dead Bait": Lv 6, 260 coin; catfish 3.0, pike 1.2, zander 1.4, carp 0.05, perch 0.1; `BiteWaitMultiplier` 1.1, `SizeBias` 0.15.
   - Yeni lure görseli / mesh gerekmiyor: mevcut `ALure` aynı görselle kalır (3.7'de olabilir). Tab/Shop listesi altı Lure'a sığmalı ve gezilebilir kalmalı (kaydırma gerekiyorsa sadece seçili satırı görünür tut).
5. **Katalog/test sabitleri:** satın alma, fiyat dengesi (`mod 13` tempo), `mod 20/21` yüzde beklentileri yeni türleri/yem ilgilerini içerecek şekilde **hesaplanıp güncellensin** (gevşetme yok, sebebini `HEADLESS_TEST.md`'ye bir cümleyle yaz). Yeni yem kimlikleri `OwnedItems` / `EquippedItems` ile kayda uyumlu (`SaveVersion` değişmez, kategori sayısı 4 kalır).

## Dokunulacak dosyalar
`Fishing/FishSpeciesCatalog.cpp`, `Lake/LakeCatalog.cpp`, `Equipment/EquipmentCatalog.cpp` (+ gerekirse `.h`), `Equipment/InventoryWidget.cpp` (liste sığması), `Fishing/FishingComponent.cpp` (yalnız test modları 28–30 ve test beklentileri), `docs/HEADLESS_TEST.md`.
Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`.

## Başsız testler
- **Mod 28** (savaş yok) → `SPECIES5 OK`: katalogda 5 tür, ID'ler benzersiz; her gölde `Weight>0` en az bir tür; yem × göl dağılımı (tohum 4321, 4000 seçim, `clear`, 12:00, aktivite **kapalı** autotest davranışı korunur): `lure_spoon` ile lake_01'de carp payı %10'un altında; `bait_boilie` ile lake_01'de carp payı %60'ın üstünde; `bait_deadfish` ile lake_03'te catfish payı %40'ın üstünde; lake_03'te hiç perch yok; yeni 3 yem satın alınabilir/kuşanılabilir (seviye ve para doğrulamasıyla), kayda yazılıp yüklenince aynı.
- **Mod 29** (savaş **simülasyonu**, saf `FFishingFightSim`, mod 16 desenindeki donanım setleriyle): carp için starter donanım ile 200 mücadelede iyi bot indirme oranı **%20–%85**, pro donanım **> %60**; catfish için starter donanım **< %15**, pro donanım **> %35**; mücadele süreleri makul (carp 15–70 sn, catfish 25–120 sn). Bu aralıklar tutmuyorsa **tür sayılarını (RunPull, stamina, PullStaminaFloor) ayarla**, aralıkları gevşetme. Sonuçları logla: `FIGHTSIM: carp starter land=.. pro land=..`.
- **Mod 30** (canlı, savaş yok) → `SPECIES5 LIVE OK`: yetkili tarafta `lure_boilie` kuşan, `SelectSpeciesForBite` ile 200 seçimde en çok carp çıkar; yem değişince dağılım değişir.
- **Eski modlar**: 3, 8, 9/10, 11/12, 13, 14/15, 16, 17, 18, 19, 20/21, 22–27 hepsi koşulsun; mod 3 `Landed 39.0 sn` / `+21 coins +67 xp` değişmesin (turna zorlanır). Mod 11/12, 14/15 kalıcılık beklentileri yeni yem katalogu yüzünden değişirse sebebi belirterek güncelle.

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Mod 28–30 geçer; eski modlar geçer.
3. `docs/HEADLESS_TEST.md` güncel.
4. Gerçek `Profile.sav` oluşmadı.
5. Yorumlar İngilizce, UI metinleri `NSLOCTEXT`.

## Commit mesajı
`feat(species): add carp and catfish species, natural baits and lake tables (step 3.4a)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
