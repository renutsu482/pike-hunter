# Görev 3.2: Gün/gece ve hava sistemi

## Hedef
Oyuna sunucu yetkili bir **oyun saati** ve **hava durumu** ekle. Güneş, gökyüzü ve sis buna göre değişsin. Saat ve hava, sonraki adımda (3.3 aktivite sistemi) ısırma olasılığını etkileyecek, o yüzden **temiz bir API** ver. Tamamı C++ ve başsız test edilebilir olmalı. **Asset / .ini / input değişikliği yok** (Level'daki `Sun` ve `SkyLight` aktörleri benim tarafımdan zaten **Movable** yapıldı).

## Tasarım (verildi, değiştirme)
1. **Veri:** `Source/PikeHunter/Weather/WeatherCatalog.h/.cpp`, `UWeatherCatalog` (UPrimaryDataAsset, CDO varsayılanları, asset gerekmez; `UEquipmentCatalog` deseni: `Get()`, `Find(FName)`).
   - `FWeatherDef`: `WeatherId` (FName), `DisplayName` (FText), `SunIntensityScale` (0..1), `SkyLightScale` (0..1), `FogDensityScale` (≥0, çarpan), `FogColorTint` (FLinearColor), `RainIntensity` (0..1, şimdilik sadece veri + HUD, görsel yağmur sonra), `Weight` (float, rastgele seçim ağırlığı), `MinDurationMinutes` / `MaxDurationMinutes` (gerçek dakika cinsinden süre).
   - Varsayılanlar: `clear` (1.0 / 1.0 / 1.0, weight 4, 8–15 dk), `cloudy` (0.45 / 0.7 / 1.3, weight 3, 6–12 dk), `rain` (0.25 / 0.5 / 1.6, rain 0.7, weight 2, 5–10 dk), `fog` (0.35 / 0.6 / 4.0, weight 1.5, 5–9 dk).
   - Yardımcı: `static FName PickNext(const UWeatherCatalog*, FName Previous, FRandomStream&)` (önceki ile aynı gelmesin; ağırlıklı; hepsi 0 ise ilk).
2. **Saf zaman matematiği** (aynı dosya ya da `Weather/TimeOfDay.h`, statik, test edilebilir):
   - Oyun saati 0..24 saat (float). `static float AdvanceHours(float Hours, float DeltaSeconds, float DayLengthRealMinutes)` (sarar).
   - `static float SunPitchDegrees(float Hours)`: gün doğumu 06:00 → ufuk (pitch 0), öğle 12:00 → +60° yükseklik (pitch -60), gün batımı 18:00 → ufuk. Gece güneş ufkun altında (pitch pozitif tarafa geçer, `DirectionalLight` zaten aşağı bakar). Sabit yaw 320° (mevcut sahne yönü korunur).
   - `static float SunIntensity(float Hours)` (0..1 eğri): gece 0'a yakın (≈0.02 ay ışığı tabanı), gündoğumu/batımı yumuşak geçiş (±45 dk), gündüz 1.
   - `static float DaylightFactor(float Hours)` = 3.3'te kullanılacak 0..1 gün ışığı, `static float TwilightFactor(float Hours)` = şafak/akşam vakti 0..1 (06:00 ve 18:00 çevresinde ±1.5 saat tepe yapan çan eğrisi). 3.3 bunları kullanacak, isimleri aynen koru.
3. **Çalışma zamanı:** `ATimeWeatherActor` (replike AActor, `bAlwaysRelevant`). `UTimeWeatherSubsystem : UWorldSubsystem`: `OnWorldBeginPlay`'te **yetkili tarafta** (`HasAuthority`), `UWorld::GetMapName`'e göre bir göl bulunuyorsa (`ULakeCatalog::GetCurrent`) ve henüz yoksa aktörü spawn eder. Replike alanlar: `GameHours` (float, `ReplicatedUsing` yok, sunucu her tick ilerletir; istemci kendi içinde sunucu değeriyle `NetUpdateFrequency` düşük (2 Hz) ama yerel olarak da ilerleterek akıcı tutulur ve sapma 0.05 saatten büyükse sunucuya yumuşak çekilir), `WeatherId`, `NextWeatherId`, `WeatherBlend` (0..1, geçiş sırasında), `DayNumber` (int32).
   - Başlangıç: yeni oyun 08:00, hava `clear`, `DayNumber` 1. Gün uzunluğu CVar `pike.time.daylength_min` (varsayılan **24** gerçek dakika), CVar `pike.time.set_hour <0-24>` (!UE_BUILD_SHIPPING) ve `pike.time.set_weather <id>` (!UE_BUILD_SHIPPING) testler/debug için.
   - Hava geçişi: süre dolunca `PickNext` ile sıradaki seçilir, 60 saniyede yumuşak geçiş (`WeatherBlend`), sonra tamam.
   - **Görsel uygulama (yalnız render yapan taraf, `FApp::CanEverRender()` ve yerel):** sahnede ilk `ADirectionalLight`, `ASkyLight`, `AExponentialHeightFog` bul (BeginPlay'te bir kez önbelleğe al; etiketler `Sun`, `SkyLight`, `HeightFog`). Her karede (ya da 10 Hz) uygula: güneş pitch/yaw + intensity = **taban 6.0** (sahnedeki başlangıç değeri, BeginPlay'te oku) × `SunIntensity` × hava ölçeği; güneş rengi: gündoğumu/batımı daha sıcak (sıcaklık ~3800K), gündüz 5600K, gece mavimsi; SkyLight intensity taban × `max(0.08, DaylightFactor)` × hava ölçeği (taban = sahnedeki başlangıç, BeginPlay'te oku); sis yoğunluğu taban × hava ölçeği (karışım), sis rengi tint. SkyLight için `RecaptureSky()` en çok **her 5 oyun dakikasında bir** (sık çağırma pahalı). Bileşen **Movable değilse** `UE_LOG Warning` yaz ve görsel uygulamayı atla, çökme olmasın.
   - Başsız test (`-nullrhi`) için görsel kısım güvenle atlanmalı, mantık (saat/hava/sunucu durumu) çalışmalı.
4. **API (3.3 için):** `UTimeWeatherSubsystem::Get(const UWorld*)` → alt sistem, `GetGameHours()`, `GetWeatherId()`, `GetWeatherDef()` (null güvenli), `GetDaylightFactor()`, `GetTwilightFactor()`. Alt sistem aktörü bulamazsa varsayılanlar: 12.0 saat, `clear`.
5. **HUD:** `ProfileHUDWidget`'a küçük bir satır ekle (sağ üst): `Day 1  08:24  Clear` formatında. Yeni widget yaratma, mevcut yapıya ekle (widget'ı asla Collapsed yapma kuralı geçerli).

## Dokunulacak dosyalar
- Yeni: `Source/PikeHunter/Weather/WeatherCatalog.h/.cpp`, `Source/PikeHunter/Weather/TimeWeatherActor.h/.cpp`, `Source/PikeHunter/Weather/TimeWeatherSubsystem.h/.cpp` (dosya bölünmesi senin kararın; sınıf/fonksiyon adları yukarıdaki gibi kalsın)
- `Fishing/FishingComponent.cpp` (yalnız yeni autotest modları 24–25), `Progression/ProfileHUDWidget.h/.cpp`
- `docs/HEADLESS_TEST.md`
- Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`. Kayıt formatı değişmiyor (zaman kaydedilmez).

## Başsız testler
- **Mod 24** (savaş yok) → `WEATHER OK`:
  - Saf matematik: `AdvanceHours` sarma ve hız (24 dk gün uzunluğunda 60 sn = 1.0 saat), `SunPitchDegrees` 6:00 ≈ 0, 12:00 ≈ -60, 18:00 ≈ 0, 0:00 > 0 (ufkun altında); `SunIntensity` gece < 0.05, 12:00 = 1, monoton geçişler (05:00→07:00 artan); `DaylightFactor`/`TwilightFactor` [0,1] aralığında, `TwilightFactor` 06:00/18:00'de tepe, 12:00/00:00'da ≈ 0.
  - Katalog: 4 hava, ID'ler benzersiz, ağırlıklar > 0, ölçekler [0,1] (sis çarpanı ≥ 0); `PickNext` önceki ile aynı vermez (1000 seçim), tohumla tekrarlanabilir, tüm havalar zamanla gelir.
  - Çalışma zamanı: dünyada `ATimeWeatherActor` oluşmuş, başlangıç 08:00 / clear / Day 1; `pike.time.set_hour 23.5` sonra simülasyonla ilerletip gece yarısını geçince `DayNumber` 2'ye çıkar ve saat sarılır; `pike.time.set_weather rain` → `GetWeatherDef()->RainIntensity > 0`; hava süre dolumu zorlanınca geçiş (`WeatherBlend` 0→1) tamamlanır, yeni hava önceki ile farklıdır. (Gerçek süre beklemek yerine test için zamanı hızlandıran bir iç fonksiyon / `ForceTick(DeltaSeconds)` kullan.)
  - Alt sistem API'si aktör yokken varsayılanları verir (12.0, clear).
- **Mod 25** (savaş yok) → `WEATHER NET OK`: aktörün replikasyon bayrakları (`bReplicates`, `bAlwaysRelevant`) ve sunucu/istemci sapma yumuşatma fonksiyonu (saf, `|fark| > 0.05` olunca çeker, sarma çevresinde 23.9 ↔ 0.1 doğru ele alınır).
- **Eski modlar bozulmamalı:** 3, 8, 9/10, 13, 14/15, 17, 18, 19, 20/21, 22/23 mutlaka koş; mod 3 `Landed` ve `Sold` sayıları aynı kalmalı (zaman sistemi bite/fight RNG'sini değiştirmemeli; kendi `FRandomStream`'ini kullan, `FMath::Rand` global akışına dokunma).

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Mod 24 ve 25 geçer, eski modlar aynı sonuçlar.
3. `docs/HEADLESS_TEST.md` güncel.
4. Gerçek `Profile.sav` oluşmadı.
5. Yorumlar İngilizce, UI metinleri `NSLOCTEXT`.

## Commit mesajı
`feat(weather): add server-authoritative time of day and weather with sun, sky and fog control (step 3.2)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
