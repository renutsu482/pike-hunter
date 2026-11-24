# Görev 3.3: Aktivite sistemi (saat + hava + yem → ısırma süresi ve tür seçimi)

## Hedef
3.2'deki oyun saati ve havayı oyuna anlam ver: **hangi tür ne zaman aktif** ve **bu yüzden ne kadar çabuk ısırma geliyor**. Veri tabanlı olmalı (tür başına), sabit sayılar koda gömülmesin. Tamamı C++ ve başsız test edilebilir. Asset / .ini / input değişikliği yok.

## Tasarım (verildi, değiştirme)
1. **`UFishData`'ya aktivite alanları ekle** (`Category="Activity"`, `EditDefaultsOnly`, 0..3 aralığı, ClampMin 0):
   - `ActivityDay`, `ActivityTwilight`, `ActivityNight` (float): günün saatine göre tür aktivitesi çarpanı.
   - `ActivityByWeather` (`TMap<FName, float>`): hava başına çarpan, olmayan hava = 1.0. Anahtarlar `clear / cloudy / rain / fog`.
   - Saat harmanı (saf fonksiyon, test edilir): `Activity = Lerp-benzeri ağırlıklı toplam`: ağırlıklar `Twilight = TwilightFactor(h)`, `Day = max(0, DaylightFactor(h) - Twilight)`, `Night = max(0, 1 - Day - Twilight)`; sonuç `(ActivityDay*Day + ActivityTwilight*Twilight + ActivityNight*Night)` (ağırlık toplamı 0 ise 1.0), sonra hava çarpanı ile çarpılır. 3.2'deki `TimeOfDay` yardımcılarını (`DaylightFactor`, `TwilightFactor`) yeniden kullan.
   - Varsayılanlar (CDO kataloğunda): 
     - **pike**: Day 1.0, Twilight 1.7, Night 0.6; clear 1.0, cloudy 1.3, rain 1.2, fog 1.2
     - **perch**: Day 1.3, Twilight 1.0, Night 0.4; clear 1.2, cloudy 1.0, rain 0.8, fog 0.7
     - **zander**: Day 0.6, Twilight 1.4, Night 1.6; clear 0.8, cloudy 1.1, rain 1.2, fog 1.3
2. **Yeni dosya `Fishing/FishActivity.h/.cpp`** (statik/saf, `UFishingComponent` içine gömme):
   - `static float ComputeSpeciesActivity(const UFishData&, float Hours, FName WeatherId)` → yukarıdaki formül.
   - `static float ComputeLakeActivity(const UFishSpeciesCatalog&, const FLakeDef* Lake, const TMap<FName,float>& LureAttraction, float Hours, FName WeatherId)` → o gölde o yemle çıkabilecek türlerin **seçim ağırlıkları ağırlığıyla ortalama aktivite** (göl/yem ağırlığı 0 olan tür sayılmaz; hiç yoksa 1.0).
   - `static float BiteWaitMultiplierFromActivity(float LakeActivity)` = `1 / clamp(LakeActivity, 0.5, 1.6)` (yüksek aktivite → daha kısa bekleme; sonuç 0.625..2.0).
   - `static EActivityRating RateActivity(float LakeActivity)`: `Poor` (<0.8), `Normal` (0.8–1.15), `Good` (1.15–1.4), `Excellent` (≥1.4). Enum `EActivityRating` aynı dosyada, `UENUM(BlueprintType)`.
3. **Canlı uygulama (`UFishingComponent`):**
   - `ScheduleBite`: bekleme süresini mevcut `Eff.BiteWaitMultiplier` ile birlikte **aktivite çarpanıyla** da çarp (zaman/hava yoksa 1.0).
   - Tür seçimi (`SelectSpeciesForBite` / `PickWeightedSpecies`): her türün ağırlığı ayrıca `ComputeSpeciesActivity` ile çarpılır (zaman/hava yoksa 1.0). Böylece gece zander, sabah-akşam turna, gündüz levrek öne çıkar.
   - **Autotest sırasında aktivite KAPALI olsun** (çarpan 1.0, tür etkisi yok): mevcut tüm modlar (1–23, 24–25) birebir aynı sonucu vermeli. Yalnızca yeni modlar 26–27 aktiviteyi açar (bir yardımcı: `IsActivityEnabled()` → `!IsAutoTestActive() || mod in {26, 27}`).
4. **HUD:** `ProfileHUDWidget`'taki saat satırının altına/yanına: `Bite activity: Good` (renk: Poor gri, Normal beyaz, Good açık yeşil, Excellent altın). Değeri `ComputeLakeActivity` ile **kuşanılmış yem ve mevcut saat/hava** için hesapla, saniyede birkaç kez güncelle (her karede değil). İpucu satırı yok, sadece bu.
5. **Map sayfası detayı:** seçili göl için türlerin yanına en aktif zamanı küçük etiket olarak yaz (`Best: dusk/dawn`, `Best: night`, `Best: day`): Twilight/Night/Day içinde en büyük `Activity*` değeri olan dilim, hepsi eşitse etiket yok. Sadece liste metnine ekleme, yeni widget yok.

## Dokunulacak dosyalar
- Yeni: `Source/PikeHunter/Fishing/FishActivity.h/.cpp`
- `Fishing/FishData.h` (alanlar), `Fishing/FishSpeciesCatalog.cpp` (turna / levrek / sudak varsayılan aktivite değerleri; **yalnızca yeni alanların değerleri**, mevcut sayıları değiştirme), `Fishing/FishingComponent.h/.cpp` (uygulama + modlar 26–27), `Progression/ProfileHUDWidget.h/.cpp`, `Equipment/InventoryWidget.cpp` (Map detay etiketi), `docs/HEADLESS_TEST.md`
- Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.gitignore`. Kayıt formatı değişmez.

## Başsız testler
- **Mod 26** (savaş yok) → `ACTIVITY OK`:
  - Saf formül: pike 06:00 (şafak) > pike 12:00 > pike 00:00; zander 00:00 > zander 12:00; perch 12:00 > perch 00:00 (`clear`). Hava: pike `cloudy` > `clear` aynı saatte; perch `fog` < `clear`. Ağırlık toplamı 0 durumu 1.0.
  - `BiteWaitMultiplierFromActivity`: sınırlar (0.5→2.0, 1.6→0.625, 1.0→1.0), monoton azalan. `RateActivity` eşik değerleri.
  - `ComputeLakeActivity`: lake_01 + spoon için 06:00 clear ile 12:00 clear sonuçları **en az %10 farklı** olmalı (hangisinin büyük olduğu varsayılan değerlerden çıkar, bunu logla); hiç türü olmayan tablo → 1.0.
  - Tür seçimi dağılımı (tohum 4321, 4000 seçim, lake_01, spoon, `clear`): 00:00'da zander payı 12:00'daki payından **büyük**; 12:00'da perch payı 00:00'dakinden büyük; sıralama monoton.
- **Mod 27** (savaş yok) → `ACTIVITY LIVE OK`: canlı bileşenle: saati 12:00/clear yap, `ScheduleBite` bekleme çarpanını oku (`AutoTestLastBiteWaitMult` benzeri bir alan ekleyebilirsin); sonra 06:00/cloudy yap, çarpan **daha küçük** (daha kısa bekleme) olmalı; HUD'un kullandığı `GetCurrentActivityRating()` Poor→Good gibi değişir.
- **Eski modlar bozulmamalı**: 3, 17, 18, 19, 20/21, 22/23, 24, 25 koş; mod 3 `Landed 39.0 sn` / `+21 coins +67 xp` aynı kalmalı; mod 20 yüzdeleri aynı.

## Kabul kriteri
1. Derleme hatasız, editör kapalı.
2. Mod 26–27 geçer, eski modlar aynı sonuçlar.
3. `docs/HEADLESS_TEST.md` güncel.
4. Gerçek `Profile.sav` oluşmadı.
5. Yorumlar İngilizce, UI metinleri `NSLOCTEXT`.

## Commit mesajı
`feat(activity): add time and weather based species activity, bite wait scaling and HUD rating (step 3.3)`

Commit'e sadece bu görevde değişen kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
