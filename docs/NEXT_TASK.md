# Görev 3.5: Görevler ve günlük hedefler (Quests)

## Hedef
Oyuna amaç ve rutin ver: **kalıcı kilometre taşı görevleri** (bir kez) ve **günlük görevler** (her gün 3 tane, rastgele ama tekrarlanabilir). Veri tabanlı, sunucu yetkili, kayıtlı, Tab menüsünde **Quests** sayfası. C++ ve başsız test. Asset / .ini / input değişikliği yok (Q/E ile sayfa gezintisi zaten var, Yukarı/Aşağı satır seçer).

## Tasarım (verildi, değiştirme)
1. **Veri:** `Source/PikeHunter/Quests/QuestCatalog.h/.cpp`, `UQuestCatalog` (UPrimaryDataAsset, CDO varsayılanları; `Get()`, `Find(FName)`; diğer katalogların deseni).
   - `EQuestKind`: `CatchAny` (herhangi tür), `CatchSpecies`, `CatchMinLength` (tür opsiyonel), `Release`, `Trophy`, `EarnCoins` (satıştan kazanılan para).
   - `FQuestDef`: `QuestId` (FName), `Title` (FText), `Description` (FText), `Kind`, `SpeciesId` (NAME_None = herhangi), `MinLengthCm` (CatchMinLength için), `Target` (int32 ≥ 1), `MinLevel` (int32), `RewardMoney`, `RewardXp`, `bDaily` (bool).
   - **Kalıcı görevler (bDaily=false) varsayılanları:**
     - `q_first_catch` Catch 1 fish, Lv1, 30 coin / 40 xp
     - `q_catch_10` Catch 10 fish, Lv1, 100 / 120
     - `q_catch_50` Catch 50 fish, Lv3, 400 / 400
     - `q_first_pike`, `q_first_perch`, `q_first_zander`, `q_first_carp` (Lv2), `q_first_catfish` (Lv5): her biri o türden 1 balık; ödül 40–150 coin / 50–200 xp (kademeli)
     - `q_pike_80` pike ≥ 80 cm (Lv2, 150 / 150), `q_zander_70` (Lv3, 150 / 150), `q_carp_80` (Lv4, 180 / 180), `q_catfish_150` (Lv6, 400 / 400)
     - `q_trophy_1` 1 trophy (Lv1, 60 / 80), `q_trophy_5` 5 trophy (Lv4, 300 / 300)
     - `q_earn_1000` satışlardan toplam 1000 coin (Lv2, 200 / 200), `q_earn_5000` (Lv5, 800 / 600)
   - **Günlük havuz (bDaily=true) varsayılanları** (ödüller küçük, günlük 3 görev ≈ bir seansın birkaç yüz coin'i): `d_catch_5` (any 5, MinLevel 1, 60 / 60), `d_catch_pike_2` (Lv1, 80 / 70), `d_catch_perch_3` (Lv1, 60 / 60), `d_catch_zander_1` (Lv2, 70 / 70), `d_catch_carp_1` (Lv2, 70 / 70), `d_length_70` (bir balık ≥ 70 cm, herhangi tür, Lv2, 100 / 90), `d_release_2` (2 balığı serbest bırak, Lv1, 50 / 80), `d_earn_150` (satıştan 150 coin, Lv1, 60 / 50), `d_trophy_1` (Lv2, 80 / 90), `d_catfish_1` (Lv5, 200 / 150).
   - Statik saf yardımcılar (test edilir): `static TArray<FName> PickDailyQuests(const UQuestCatalog*, int32 DayNumber, int32 PlayerLevel, int32 Count)` — yalnız `bDaily` ve `MinLevel <= PlayerLevel` olanlardan, `DayNumber` tohumlu `FRandomStream` ile **birbirinden farklı** `Count` kadar seçer (havuz küçükse olanı ver); aynı gün+seviye = aynı sonuç. `static int32 CurrentDayNumber()` = UTC takvim günü (`FDateTime::UtcNow().GetDate().GetJulianDay()` ya da gün sayısı), CVar `pike.quest.day` (>0 ise o değeri döndür, `!UE_BUILD_SHIPPING`).
2. **Çalışma zamanı:** `UQuestComponent` (karakterde, diğer bileşenler gibi eklenir; `PikeHunterCharacter` yapıcısına bak). Sunucu yetkili:
   - Durum: `TMap<FName,int32> Progress`, `TArray<FName> CompletedQuests` (kalıcı biten), `int32 DailyDay`, `TArray<FName> DailyIds` (3 günlük), `TArray<FName> DailyCompleted`. İstemci menü için **replike kompakt dizi** `TArray<FQuestProgressEntry>` (`QuestId`, `Progress`, `Target`, `bCompleted`, `bDaily`) — yalnız **görünür görevler** (açık kalıcılar + bugünün günlükleri, bitenler dahil).
   - Olay girişi: `OnCatchDecided(const FCaughtFish& Fish, ECatchDecision Decision, int32 CoinsEarned)` (server). `UPlayerProfileComponent::ApplySale/ApplyTrophy/ApplyRelease` sonunda (para/XP işlenip kayıt öncesi değil, **işlem tamamlandıktan sonra**) çağırır. Kurallar: **tüm kararlar** (Sell/Trophy/Release) `CatchAny`/`CatchSpecies`/`CatchMinLength` ilerletir; `Release` ek olarak `Release`; `Trophy` ek olarak `Trophy`; `EarnCoins` yalnız Sell'den `CoinsEarned` kadar.
   - Tamamlanınca **bir kez** ödül: `RewardMoney` + `RewardXp` profile eklenir (ödül kendisi başka görevi tetiklemez; `EarnCoins` ödül parasını saymaz) ve kayıt yazılır. HUD'da kısa mesaj: `Quest complete: <Title>  +<coins> coins  +<xp> xp` (mevcut bir HUD mesaj satırı varsa onu kullan; yoksa `ProfileHUDWidget`'a ~4 sn görünen tek satır ekle, widget'ı asla Collapsed yapma kuralı geçerli).
   - Gün değişimi: `EnsureDaily()` (BeginPlay/Load ve periyodik 60 sn): `CurrentDayNumber() != DailyDay` ise günlükleri yeniden seç, günlük ilerlemeleri ve `DailyCompleted`'ı sıfırla; kalıcılara dokunma. Seviye atlayınca yeni kilit açılan **kalıcı** görevler görünür olur; günlük set gün içinde sabit kalır.
   - **Autotest sırasında** olay girişi çalışsın ama ödül ve kayıt mevcut test slotuna yazılsın; **mevcut modların sayıları değişmemeli**: para/XP beklentileri (ör. mod 3 `+21 coins +67 xp`, mod 8/9/10/20 sabitleri) quest ödülleriyle bozulmasın diye **quest sistemi autotest'te varsayılan KAPALI** (yalnız yeni modlar 34–35 açar; `IsQuestSystemEnabled()` = `!IsAutoTestActive() || mod in {34,35}`).
3. **Kayıt: SaveVersion 6.** Alanlar: `QuestProgress` (TMap<FName,int32>), `CompletedQuests`, `DailyDay`, `DailyIds`, `DailyCompleted`. v1–v5 kayıtlar boş quest durumu ile açılır (para/XP/envanter aynen korunur).
4. **UI:** `EMenuPage::Quests` ekle (sıra: Inventory → Shop → Map → **Quests**, Q/E döngüsel). Sayfa: iki bölüm başlığı `Daily` (3 satır) ve `Milestones` (kalan kalıcılar, yakın olanlar önce, en fazla ~10 satır görünür, seçili satır kaydırma ile görünür kalsın), her satırda `Title  2/5` ve bitenler `Done` işaretli. Detay paneli: açıklama, ödül, MinLevel. Yukarı/Aşağı gezer, **Enter bir şey yapmaz** (ödüller otomatik).

## Dokunulacak dosyalar
- Yeni: `Source/PikeHunter/Quests/QuestCatalog.h/.cpp`, `Source/PikeHunter/Quests/QuestComponent.h/.cpp`
- `PikeHunterCharacter.h/.cpp` (bileşen ekle), `Progression/PlayerProfileComponent.h/.cpp` (olay çağrısı, kayıt), `Progression/PikeSaveGame.h` (v6), `Progression/ProfileHUDWidget.h/.cpp` (mesaj), `Equipment/EquipmentTypes.h` (EMenuPage::Quests), `Equipment/InventoryComponent.h/.cpp` (sayfa döngüsü + seçim), `Equipment/InventoryWidget.h/.cpp` (sayfa çizimi), `Fishing/FishingComponent.cpp` (yalnız test modları 34–35), `docs/HEADLESS_TEST.md`
- Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`.

## Başsız testler
- **Mod 34** (savaş yok) → `QUEST OK` (slotu **silmeden** bırakır):
  - Katalog: QuestId benzersiz, `Target ≥ 1`, ödüller > 0, `SpeciesId` varsa `UFishSpeciesCatalog`'da var, `CatchMinLength` için `MinLengthCm` > 0.
  - `PickDailyQuests`: her seferinde 3 farklı, hepsi `bDaily` ve `MinLevel ≤ seviye`; aynı (gün, seviye) → aynı liste; 30 ardışık gün içinde en az 6 farklı küme; seviye 1'de `d_catfish_1` hiç çıkmaz.
  - Olay işleme (`pike.quest.day` ile günü sabitle): pike 85 cm Sell → `q_first_catch`, `q_first_pike`, `q_pike_80`, (günlükte varsa) ilgili günlükler ilerler; ödüller **bir kez** verilir (aynı olay tekrarlansa bile `CompletedQuests` içinde tekrar ödül yok); para/XP toplamları doğru; ödülden gelen para `EarnCoins`'e sayılmaz; Release `d_release_2`/`CatchAny`'yi ilerletir ama `EarnCoins`'e katmaz; Trophy `q_trophy_1`'i ilerletir.
  - Gün değişimi: günü +1 yap, günlükler yeniden seçilir, günlük ilerleme ve `DailyCompleted` sıfırlanır, kalıcı ilerleme ve `CompletedQuests` korunur.
  - Kayıt: kaydet → belleği sıfırla → yükle → aynı durum; **v5 kayıt migration** (elle `SaveVersion=5` kayıt üret → yükle → quest durumu boş, para/XP/envanter aynı).
  - Menü: PageNext ile Quests sayfasına gel, Yukarı/Aşağı seçimi sınırlar içinde kalır, Enter hiçbir şey değiştirmez.
- **Mod 35** (**ayrı süreç**) → `QUEST PERSIST OK`: mod 34'ün bıraktığı slottan quest durumu okunur.
- **Eski modlar:** 3, 8, 9/10, 11/12, 13, 14/15, 16, 17, 18, 19, 20/21, 22–33 hepsi koşulsun; SaveVersion 6'ya geçişte mod 10/12/15/21/23/33 beklentileri bozulursa nedenini yazarak düzelt. Mod 3 `Landed 39.0 sn` / `+21 coins +67 xp` aynı kalmalı.

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Mod 34–35 geçer, eski modlar geçer.
3. `docs/HEADLESS_TEST.md` güncel.
4. Gerçek `Profile.sav` oluşmadı.
5. Yorumlar İngilizce, UI metinleri `NSLOCTEXT`.

## Commit mesajı
`feat(quests): add milestone and daily quests with rewards, save v6 and Quests menu page (step 3.5)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
