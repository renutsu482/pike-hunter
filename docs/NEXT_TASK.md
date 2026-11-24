# Görev 3.7a: Gerçek göl geçişi, göle özel hava ağırlıkları ve göl başına testler

## Hedef
Göl 2 (`Lvl_Lake02`, Misty Lake) ve göl 3 (`Lvl_Lake03`, Deep Lake) haritalarını **Claude Python ile üretecek** (bu görevden sonra eklenir, sen yapma). Bu görev, o haritalar gelince her şeyin **gerçekten çalışması** için kod tarafını hazırlar: göle özel hava ağırlıkları, açılışta son göle gitme, göle varınca konum/kayıt güncelleme ve her harita için başsız test. Asset / `.ini` / input değişikliği yok. `Content/` ve `Tools/` dosyalarına dokunma.

## Tasarım (verildi, değiştirme)
1. **Göle özel hava ağırlığı:** `FLakeDef`'e `WeatherWeightMultipliers` (`TMap<FName,float>`, olmayan = 1.0) ekle (`Lake/LakeCatalog`). Varsayılanlar: `lake_02` (Misty): `fog` 4.0, `clear` 0.6, `cloudy` 1.2; `lake_03` (Deep): `clear` 1.3, `rain` 0.8, `fog` 0.4; `lake_01` boş (davranış aynı). `UWeatherCatalog::PickNext` mevcut imzasını **bozma**; yanına `PickNext(const UWeatherCatalog*, FName Previous, const FLakeDef* Lake, FRandomStream&)` aşırı yüklemesi ekle (lake yoksa eskisiyle aynı). `ATimeWeatherActor` sıradaki havayı seçerken **mevcut gölü** (`ULakeCatalog::GetCurrent`) kullanır. Başlangıç havası: `lake_02` için `fog`, diğerleri `clear` (yeni oyun / harita yükleme; autotest davranışı değişmesin: autotest'te hep `clear`).
2. **Göle varınca kayıt:** `UPlayerProfileComponent` (veya mevcut güvenli yer) `LoadProfile` sonrası **şu anki haritanın gölünü** bulur ve `LastLakeId`'yi ona ayarlar (gölde değilse dokunma); kaydı gereksiz yazmasın (değer değişmediyse yazma). `Server_TravelToLake` mevcut akışı aynen kalır (başarıda önce kayıt, sonra `ServerTravel`).
3. **Açılışta son göle git:** Oyun açılır (`Lvl_Lake01`, varsayılan harita), profil yüklenir, `LastLakeId` başka bir göl ve o gölün haritası paket olarak mevcut ve oyuncu seviyesi yeterliyse **bir kez** otomatik `ServerTravel`. Döngü koruması: `UGameInstance` üstünde (ya da statik) `bStartupLakeTravelDone` bayrağı; travel sonrası tekrar tetiklenmez; **autotest sırasında kapalı**; dedicated/client'ta çalışmaz (yalnız yetkili taraf). Seviye yetmiyorsa veya harita yoksa sessizce atla ve log yaz.
4. **Mod parametresi:** `pike.fishing.autotest` modları zaten harita adına bakmadan çalışır; yeni modlar **haritaya özel** olduğunu kendi içinde doğrular.

## Başsız testler (Tools\run_autotests.ps1'e `-Map` parametresi **eklendi**, ör. `-Map /Game/Lake/Lvl_Lake02`)
- **Mod 37** (savaş yok, **her haritada** çalışır) → `LAKEWEATHER OK`: `PickNext(lake)` ile 4000 seçimde (tohumlu): lake_02'de `fog` payı en yüksek ve `clear` payından büyük; lake_03'te `fog` en düşük, `clear` en yüksek; lake_01 payları eski `PickNext` ile aynı dağılım; önceki ile aynı hava hiç gelmez; `LastLakeId` güncelleme mantığı: bulunulan haritanın gölü `lake_X` ise `LoadProfile` sonrası `LastLakeId == lake_X` (haritadan bağımsız çalışması için `GetCurrent` sonucunu kullan; harita gölsüzse değişmez).
- **Mod 38** (savaş yok, **yalnız `Lvl_Lake02`**) → `LAKE02 OK`: `GetCurrent` = `lake_02`; `ATimeWeatherActor` oluşmuş ve başlangıç havası `fog`; `SelectSpeciesForBite` (spoon, tohum 4321) 2000 seçimde: carp ve perch ve zander ve pike hepsi var, catfish payı > 0 ama < %15; oyuncu `PlayerStart`'tan doğdu ve `FishingWater` (BP_FishingWater) dünyada en az 1 adet var; `UFishingComponent` gölde atış yapabilir (Idle durumunda, `ULakeCatalog` ile eşleşen su hacmi). Harita yoksa test **SKIP** yazar ve `LAKE02 SKIP` basar (başarısız sayılmaz, çünkü harita sonradan eklenecek).
- **Mod 39** (savaş yok, **yalnız `Lvl_Lake03`**) → `LAKE03 OK`: `GetCurrent` = `lake_03`; 2000 seçimde perch **hiç yok**, `bait_deadfish` ile catfish payı > %35; başlangıç havası `clear`; `FishingWater` var. Harita yoksa `LAKE03 SKIP`.
- **Eski modlar:** 3, 8–15, 20–36 koşulsun; mod 3 `Landed 39.0 sn` / `+21 coins +67 xp` aynı kalmalı. Quest sistemi autotest'te kapalı kalmaya devam eder.
- `docs/HEADLESS_TEST.md`: yeni modlar, `-Map` kullanımı (Lvl_Lake02/03 için örnek komutlar) ve beklenen satırlar.

## Dokunulacak dosyalar
`Lake/LakeCatalog.h/.cpp`, `Weather/WeatherCatalog.h/.cpp`, `Weather/TimeWeatherActor.h/.cpp` (başlangıç havası ve gölle seçim), `Progression/PlayerProfileComponent.h/.cpp`, `Equipment/InventoryComponent.cpp` (yalnız gerekirse; travel akışı korunur), `PikeHunterGameInstance` gerekiyorsa mevcut GameInstance yok ise **yeni sınıf ekleme, bayrağı statik değişkenle tut**, `Fishing/FishingComponent.cpp` (yalnız yeni test modları 37–39), `docs/HEADLESS_TEST.md`.
Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`.

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Mod 37 `Lvl_Lake01`'de geçer; 38 ve 39 `Lvl_Lake01`'de çalıştırılırsa **uyarı verip atlar** (yanlış harita) ve `SKIP` basar; eski modlar aynı.
3. `docs/HEADLESS_TEST.md` güncel.
4. Gerçek `Profile.sav` oluşmadı.
5. Yorumlar İngilizce, yeni metinler `NSLOCTEXT`.

## Commit mesajı
`feat(lakes): add per-lake weather weights, startup lake travel and per-map tests (step 3.7a)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
