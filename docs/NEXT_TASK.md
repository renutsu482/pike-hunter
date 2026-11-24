# Görev 3.4b: Leader (çelik tel) ekipman kategorisi ve diş kesmesi riski

## Hedef
Ekipmana **5. kategori: Leader** ekle. Turna ve sudak dişleriyle misinayı kesebilir (**bite-off**); çelik tel (steel leader) bunu önler ama balıkları biraz ürkütür (ısırma gecikir). Veri tabanlı, C++ ve başsız test. Asset / .ini / input değişikliği yok (Tab menüsü mevcut Sol/Sağ ile kategori gezer, 5. kategori de gezilir olmalı).

## Tasarım (verildi, değiştirme)
1. **Kategori:** `EEquipmentCategory::Leader` ekle (sıra: Rod, Reel, Line, Lure, **Leader**), `EquipmentCategoryCount` = 5. Menü kategori sekmesi 5 olur (başlık satırı sığmalı).
2. **Yeni istatistik:** `FEquipmentStats::ToothProof` (0..1, varsayılan 0) ve `FEffectiveTackle::ToothProof` (birleştirmede **yalnız Leader öğesinden** gelir; diğer kategoriler 0 verir).
3. **3 yeni öğe** (`UEquipmentCatalog` varsayılanları, mevcut item alanları: ad, fiyat, seviye, stats):
   - `leader_mono` "Mono Leader": **starter** (Lv 1, 0 coin), `ToothProof` 0.
   - `leader_fluoro` "Fluorocarbon Leader": Lv 3, 90 coin, `ToothProof` 0.45, `BiteWaitMultiplier` 0.95 (görünmez, daha çabuk ısırır).
   - `leader_steel` "Steel Leader": Lv 5, 160 coin, `ToothProof` 1.0, `BiteWaitMultiplier` 1.15 (balık ürker).
   Starter fallback mantığı mevcut kategoriler gibi (`EnsureStarters`, bilinmeyen id → starter).
4. **Kayıt: SaveVersion 5.** v1–v4 kayıtlarında `EquippedItems` 4 elemandır → yüklerken 5'e tamamlanır (`leader_mono` kuşanılı + sahip), sahip olunanlara `leader_mono` eklenir. Mevcut yem/ekipman kalıcılığı bozulmasın. `CurrentSaveVersion` ve `SaveVersion` = 5.
5. **Bite-off riski (veri tabanlı):**
   - `UFishData::BiteOffRiskPerSec` (float ≥ 0, `Category="Fight"`): pike **0.010**, zander **0.004**, diğerleri (perch, carp, catfish) **0**.
   - Mücadelede (saf `FFishingFightSim` içinde tercih edilir, kendi `FRandomStream`'iyle; **mevcut sim sonuçlarını/RNG akışını değiştirmemeli**), balığın **koşu (Running) veya head-shake fazında** her saniye şansı: `BiteOffRiskPerSec * (1 - ToothProof)` (head-shake fazında ×2). Tetiklenirse mücadele **kayıp** olarak biter: mevcut `LineBroken` durumunu kullan ama yeni `ELossReason` (`LineSnapped`, `BiteOff`, `FishThrewHook`; varsayılan eski davranış) ile HUD'daki kayıp mesajı ayrışsın: `"The pike bit through your leader! Try a steel leader."` (tür adına göre `%s`).
   - Katalog 5 kategoriyi birleştirirken `GetEffectiveStats` ve sim `FFightTackle`'a `ToothProof` taşınır.
   - **Autotest sırasında bite-off KAPALI** (risk 0) mod 1–30 için; yalnız yeni modlar 31–32 açar (mod 3 / 17 / 18 / 19 sonuçları birebir aynı kalmalı).
6. **UI:** Tab/Shop'ta Leader sekmesi, detay panelinde `Tooth proof: 45%`. Balık HUD'unda ek bir şey yok.

## Dokunulacak dosyalar
`Equipment/EquipmentTypes.h`, `Equipment/EquipmentCatalog.cpp/.h`, `Equipment/InventoryComponent.cpp/.h`, `Equipment/InventoryWidget.cpp`, `Fishing/FishData.h`, `Fishing/FishSpeciesCatalog.cpp` (yalnız yeni alan değerleri), `Fishing/FishingFight.h/.cpp`, `Fishing/FishingComponent.h/.cpp`, `Fishing/FishingHUDWidget.cpp` (kayıp mesajı), `Fishing/FishingTypes.h` (ELossReason), `Progression/PikeSaveGame.h`, `Progression/PlayerProfileComponent.cpp`, `docs/HEADLESS_TEST.md`.
Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`.

## Başsız testler
- **Mod 31** (savaş **simülasyonu**, mod 16/29 desenindeki donanımlarla, pike, **bite-off açık**, iyi bot, 300 mücadele): `leader_mono` ile bite-off oranı **%10–%40**, `leader_fluoro` ile mono'nun **yarısına yakın** (mono oranının %35–%75'i), `leader_steel` ile **%0**. Sudak mono ile **%3–%20**, sazan/levrek/yayın her leader'da **%0**. Aralıklar tutmuyorsa `BiteOffRiskPerSec` değerlerini ayarla (aralıkları gevşetme); logla: `BITEOFF: pike mono=..% fluoro=..% steel=..%`. Sonuç satırı `BITEOFF OK`.
- **Mod 32** (savaş yok): katalog 5 kategori × öğeler, `MergeStats` leader birleşmesi (`ToothProof` yalnız leader'dan, `BiteWaitMultiplier` çarpanlar birleşir), satın alma/kuşanma, **v4 kayıt migration** (4 elemanlı `EquippedItems` içeren eski kaydı elle üret → yükle → 5 eleman + `leader_mono`), kaydet/yükle kalıcılığı, bilinmeyen leader id → starter → `LEADER OK` (slotu silmeden bırakır, `leader_steel` sahip+kuşanılmış), **mod 33** (ayrı süreç) → `LEADER PERSIST OK`.
- **Eski modlar:** 3, 11/12, 13, 14/15, 16, 17, 18, 19, 20/21, 22–30 koşulsun. 5. kategori nedeniyle mod 11/12/14/15 beklentileri değişirse (ör. envanter eleman sayısı) güncelle ve sebebi `HEADLESS_TEST.md`'ye yaz. Mod 3 `Landed 39.0 sn` / `+21 coins +67 xp` aynı kalmalı.

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Mod 31–33 geçer, eski modlar geçer.
3. `docs/HEADLESS_TEST.md` güncel.
4. Gerçek `Profile.sav` oluşmadı.
5. Yorumlar İngilizce, UI metinleri `NSLOCTEXT`.

## Commit mesajı
`feat(equipment): add leader category with tooth-proof stat and bite-off risk (step 3.4b)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
