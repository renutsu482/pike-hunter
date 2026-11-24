# Görev 3.6: Balık günlüğü (Journal) ve trofe odası (Trophies) sayfaları

## Hedef
Tab menüsüne iki yeni sayfa ekle: **Journal** (tür bazlı yakalama sayıları ve rekorlar, keşfedilmemiş türler "???") ve **Trophies** (trofe odası listesi, istenirse bir trofeyi satma). Mevcut verileri kullanır, yeni kayıt alanı **yok** (SaveVersion değişmez). C++ ve başsız test. Asset / .ini / input değişikliği yok (Q/E sayfa gezintisi, Yukarı/Aşağı satır, Enter onay, Backspace geri/kapat zaten var).

## Tasarım (verildi, değiştirme)
1. **Sayfalar:** `EMenuPage`'e `Journal` ve `Trophies` ekle. Sıra: Inventory → Shop → Map → Quests → **Journal** → **Trophies**, Q/E döngüsel (6 sayfa). Sayfa başlığı satırı 6 sekmeye sığmalı (gerekirse kısa adlar).
2. **İstemciye veri (replikasyon):** `CatchCountBySpecies` / `BestLengthBySpecies` TMap'leri sunucuda, istemci menüsü göremez. `UPlayerProfileComponent`'e replike kompakt dizi ekle: `USTRUCT FSpeciesRecord { FName SpeciesId; int32 Count; float BestLengthCm; }` ve `UPROPERTY(Replicated) TArray<FSpeciesRecord> SpeciesRecords` (yalnız **keşfedilmiş** türler; her yakalama / yükleme / sıfırlama sonrası TMap'lerden yeniden üretilir; sunucuda `RebuildSpeciesRecords()`). `Trophies` zaten replike.
3. **Journal sayfası:** `UFishSpeciesCatalog` sırasıyla tüm türler (5 satır). Keşfedilmiş: `Northern Pike    Caught 12   Best 94 cm`; keşfedilmemiş: `???    Not caught yet`. Üstte `Discovered 3/5`. Seçili tür için detay paneli: yakalama sayısı, rekor boy, **bulunduğu göller** (`ULakeCatalog` tablosundan, ağırlığı > 0 olan göllerin adları; kilitli göl adı da yazılır), **en aktif zaman** etiketi (3.3'teki `Best:` mantığını yeniden kullan; keşfedilmemiş türlerde ipucu olarak sadece göl adları görünür, aktivite etiketi `???`). Yeni widget sınıfı yok, mevcut `UInventoryWidget` Slate yapısına çiz.
4. **Trophies sayfası:** `Trophies` dizisi ağırlığa göre azalan sırada (kapasite satırı `Trophy room 7/10`). Satır: `Northern Pike   94 cm   6.2 kg   Rare`. Boş oda: `No trophies yet. Press T on the catch screen to keep a fish.`. Seçili trofe için detay: tür, boy, ağırlık, nadirlik, mücadele süresi, **sat değeri**.
   - **Enter** seçili trofeyi satmayı **iki adımda** onaylar: ilk Enter'da durum satırında `Press Enter again to sell for N coins (Backspace cancels)` (3 saniye geçerli, seçim/sayfa değişirse iptal), ikinci Enter satar. Sat değeri = `ComputeSalePrice(fish) * 0.6` (yuvarlama aşağı, en az 1). **XP verilmez** (trofe alınırken zaten verilmişti); `TotalCatches` ve türe özel sayaçlar **değişmez**. Sunucu yetkili: `UPlayerProfileComponent::SellTrophy(int32 Index)` + istemci → `Server_SellTrophy(int32 Index)` RPC (InventoryComponent veya Profile üzerinden, mevcut shop RPC deseni gibi). Geçersiz index / boş oda → reddedilir, mesaj `Nothing to sell`. Başarıda kayıt yazılır.
   - Quest sistemi: trofe satışı `EarnCoins` görevlerine **sayılmasın** (yalnız yakalama sonrası Sell sayılır).
5. **Menü mesajları:** mevcut `SetMenuMessage` deseni; sayfa değişince eski mesaj temizlenir.

## Dokunulacak dosyalar
`Progression/PlayerProfileComponent.h/.cpp` (SpeciesRecords, SellTrophy, RebuildSpeciesRecords), `Equipment/EquipmentTypes.h` (EMenuPage), `Equipment/InventoryComponent.h/.cpp` (sayfa döngüsü, seçim, Trophy sat onayı, RPC), `Equipment/InventoryWidget.h/.cpp` (iki sayfa çizimi), `Fishing/FishingComponent.cpp` (yalnız test modu 36), `docs/HEADLESS_TEST.md`.
Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`, kayıt formatı.

## Başsız testler
- **Mod 36** (savaş yok, quest kapalı) → `JOURNAL OK`:
  - Boş profil: `SpeciesRecords` boş, `Discovered 0/5`; pike + perch yakala (sahte `FCaughtFish` ile `ApplySale`/`ApplyRelease`) → 2 kayıt, sayılar ve rekor boylar doğru, pike 2. yakalamada boy rekoru yalnız daha uzunsa güncellenir.
  - Kaydet → belleği sıfırla → yükle → `SpeciesRecords` yeniden üretilir (aynı sayılar).
  - Günlük metin üretimi (saf yardımcı fonksiyon): keşfedilmiş / keşfedilmemiş satır biçimi, `Discovered N/5`, tür→göl listesi (carp lake_01,02,03; catfish yalnız lake_02,03; perch lake_01,02), lake_03'te perch yok.
  - Trofe sırası: farklı ağırlıklarda 4 trofe ekle → sıralı liste azalan ağırlık; `SellTrophy(0)` doğru para (`floor(price*0.6)`, min 1), XP **değişmez**, `TotalCatches` değişmez, trofe sayısı 1 azalır, kayıt yazıldı; geçersiz index reddedilir ve para değişmez; boş odada reddedilir; menü simülasyonu: Trophies sayfasında Enter → onay mesajı (satış olmaz), ikinci Enter → satış; sayfa değiştirip Enter → onay sıfırlanır (satış olmaz).
  - Menü: PageNext ×6 → başa döner, PagePrev ters.
- **Eski modlar:** 3, 8–15, 20/21, 22–35 koşulsun. Mod 3 `Landed 39.0 sn` / `+21 coins +67 xp` aynı kalmalı.

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Mod 36 geçer, eski modlar geçer.
3. `docs/HEADLESS_TEST.md` güncel.
4. Gerçek `Profile.sav` oluşmadı.
5. Yorumlar İngilizce, UI metinleri `NSLOCTEXT`.

## Commit mesajı
`feat(menu): add Journal and Trophies pages with species records and trophy selling (step 3.6)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
