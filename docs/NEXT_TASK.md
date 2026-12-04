# Görev 14.1: Gerçekçilik turu 1, atış dinamiği (geri sallanma, ileri kırbaçlama, takip, su girişi)

## Bağlam
Recep oyunu "daha gerçekçi" istiyor (projenin 1 numaralı önceliği). Örnek şikâyet: **olta atarken önce geriye doğru gitmeli (ivmelenmek için), bizde sabit kalıyor.** Kod incelemesi (Claude):
- `UFishingComponent` `Charging` durumunda **olta hiç hareket etmiyor**: `URodBendComponent` sadece gerilim/yan/gevşeklik eğilmesi, nefes/yürüme/bakış sallanması, `Kick` darbesi var; **atış pozu yok** (geri sallanma, ileri kırbaçlama, takip hareketi).
- Yem `Server_ReleaseCast` içinde anında `view + 80 cm` önünde doğuyor ve sabit hızla uçuyor. Oltanın ucundan çıkmış gibi görünmüyor.
- Yem suya girince sadece ses var (`SplashLure`); görsel sıçrama halkası/damlası yok, yem yüzeye yapışık sinüs ile sallanıyor (suya girişte batıp çıkma yok).
**Önemli kural: sunucu yetkili atış mantığı ve zamanlaması DEĞİŞMEZ.** Güç hesabı, doğma noktası, hız, `Launch(...)` çağrısı, bekleme süreleri aynı kalacak (mod 3 değişmezi: `Landed 39.0 sn` ve `+21 coins +67 xp`). Tüm yenilikler **kozmetik** (yerel görsel) olacak. Python/asset/`.ini` yok (Claude yapar).

## Yapılacaklar
1. **Atış pozu (`URodBendComponent`):** yeni giriş `SetCastCharge(float Alpha01)` + `TriggerCastWhip(float Power01)`; `ApplyRootTransform` içinde taban + view bob'un üstüne **atış pozu** uygula:
   - **Şarj (Charging):** Alpha 0→1 olurken olta **geriye ve yukarı** gider: pitch +10…+38° (uç yukarı/arkaya), kök konum **−6…−14 cm geri (omuza doğru)**, hafif sağa yatma (roll +4°), yumuşak yaylı geçiş (≈ 0.3–0.4 sn, ease-out, kritik sönümlü yay). Alpha > 0.85'te çok hafif titreme (±0.3°, 9 Hz). Şarj iptal/biterse yumuşakça geri döner.
   - **Bırakış (release):** `TriggerCastWhip(Power)`: olta hızlıca **ileri ve aşağı** kırbaçlanır: pitch ≈ −(14…28)° × Power (≈ 0.10–0.14 sn ease-in), sonra **sönümlü yay ile aşırı salınım** (≈ 0.5–0.6 sn, 1–2 salınım) ve nötre döner. Aynı anda mevcut `Kick(0.6…1.4 × Power)` çağrılır (uç eğilmesi). Eller zaten olta uzayında, oltayla gider.
   - Gövde/kamera: bırakışta kamera pitch'ine çok hafif **geri tepme** (−0.6…−1.2° × Power, 0.2 sn'de geri) ve şarjda çok hafif öne eğilme (−0.3°). Fare bakışını bozma: yalnızca kozmetik ofset (`GetViewBobRotationOffset` benzeri, `ControlRotation` değiştirme).
2. **Kablolama (`FishingComponent` + `PikeHunterCharacter`):** `State == Charging` iken yerel `ComputeChargeAlpha()` değerini FP ve TP olta bileşenine ver (her tick, yalnız kozmetik; istemcide `State` zaten çoğaltılıyor, `GetChargeAlphaForUI()` benzeri varsa onu kullan). `State` `Charging → LureInFlight` geçişinde (sunucuda ve istemcide, `OnRep` ya da tick karşılaştırması) bir kez `TriggerCastWhip(lastAlpha)` çağır. **Üçüncü şahıs (TP) oltası da aynı pozu uygulasın** (başkaları da görsün). Şarj hiç başlamadan kalan durumlarda poz sıfır.
3. **Yem olta ucundan çıkmış gibi:** `ALure` doğma noktası ve hızı **aynı kalıyor**. Görsel olarak yemin ilk ~0.12 sn'si için bir **kozmetik başlangıç ofseti** ekleme: `ALure::VisualMesh` göreli konumunu (ve hat ucunu) doğma anında **olta ucu dünya konumuna** (`FP/TP GetTipWorldLocation()`) taşı, 0.12 sn içinde (ease-out) `(0,0,0)` göreli konuma kaydır. Yalnız `VisualMesh` taşınır, `CollisionSphere` aynı kalır (fizik/sunucu aynı). Olta ucu bilinmiyorsa (TP/null) atla.
4. **Hat uçuşta:** `FishingLineComponent` uçuş sırasında hattı oltanın ucundan yeme çizsin, **sarkma** ile (uçuşun başında belirgin kavis/sarkma, hız arttıkça gerilip düzleşir; yem suya girince serbest hat hafif sarkar). Zaten varsa **sarkma/titreşim** ekle, yoksa temel çizgi + sarkma. Maliyet < 0.3 ms.
5. **Suya giriş (`ALure::EnterWater` çevresi, kozmetik):**
   - `UCatchEffectsComponent::SpawnSplashBurst` (var) ile yem suya girince **sıçrama**: halka sayısı ve damla sayısı giriş hızıyla orantılı (yavaş: 1 halka 4 damla, hızlı: 3 halka 14 damla), yalnız yerel görsel. Zaten çağrılıyorsa sayıları hıza bağla.
   - **Yüzeyde genişleyen dalga halkası** yemin etrafında (yeni ince `SM_SplashRing` yeniden kullan, 2.5 sn'de 60 cm'e genişleyip solar; yem yüzeyde dururken her ~3 sn'de hafif bir halka).
   - **Batıp çıkma:** yem girişte 3–5 cm batar, sönümlü yayla (≈ 0.7 sn) yüzeye çıkar; `bBiting` kendi dalgalanmasını bozmaz. Dikkat: yalnız `UpdateVisualOrientation` içindeki `Loc.Z` ofsetine ekle; `WaterSurfaceZ`/`BiteBaseLocation` değerleri ve sunucu mantığı aynı kalsın.
6. **Yeni başsız test mod 62 (`pike.fishing.autotest 62`)** ve log: `AutoTest: CASTPOSE OK`: (a) `Charging` başladıktan 0.6 sn sonra FP olta kök pitch ofseti > +20° ve konum ofseti Y/X geri (−6 cm'den fazla), (b) bırakıştan sonra 0.2 sn içinde pitch ofseti < −8° (kırbaçlama), 1.2 sn sonra |pitch ofseti| < 3° (nötr), (c) TP olta bileşeni de aynı yönde poz aldı, (d) şarj hiç yoksa poz ≈ 0. Mod 3 değişmezi bozulmayacak.
7. **Yeni sahne karesi:** `pike.shots 1` içine `s39_cast_backswing` (şarj tam, olta geride, el/olta açıkça geriye eğik) ve `s40_cast_whip` (bırakıştan ~0.1 sn sonra olta ileride, yem olta ucunda/yeni doğmuş) ekle. **PNG'lere bak** ve gerekiyorsa değerleri ayarla; raporda ne gördüğünü yaz.
8. `docs/HEADLESS_TEST.md`: mod 62, `s39`/`s40` ekle.

## Dokunulacak dosyalar
`Fishing/RodBendComponent.*`, `Fishing/FishingComponent.*`, `Fishing/Lure.*`, `Fishing/FishingLineComponent.*`, `Fishing/CatchEffects.*` (gerekirse), `PikeHunterCharacter.*`, `Fishing/StageShotTool.*`, `docs/HEADLESS_TEST.md`.
Dokunma: `STATUS.md`, `docs/NEXT_TASK.md`, `CLAUDE.md`, `PIKE_HUNTER_GDD.md`, `Tools/`, `Content/`, `.ini`, `.uproject`, `.gitignore`, sunucu yetkili atış hesabı, kayıt formatı, `AFishingWater` hacmi.

## Başsız testler
Mod 62 (yeni), 61, 44, **3 (`Landed 39.0 sn` / `+21 coins +67 xp` aynı)**, 51–54, 60, `pike.shots 1` (s39–s40 dahil), `pike.shots 2`, net 1–5, 7, 8 aynı geçmeli (net 2'de zaman zaman `jump=0` rastlantısı, bir kez tekrar et). FPS: atış sırasında ek maliyet < 0.5 ms (sayı ver). Log'da `Ensure`/`Template Mismatch` yok.

## Kabul kriteri
1. Derleme hatasız, editör kapalı. 2. Testler geçer (mod 3 değişmez). 3. `s39`/`s40` karelerinde olta şarjda geride, bırakışta ileride, yem olta ucunda (Claude bakacak). 4. Yorumlar İngilizce.

## Commit mesajı
`feat(fishing): cast dynamics (backswing, whip, lure from rod tip, line sag, splash + ripple + dip) (step 14.1)`

Commit'e yalnız ilgili kod dosyalarını ve `docs/HEADLESS_TEST.md`'yi ekle.
