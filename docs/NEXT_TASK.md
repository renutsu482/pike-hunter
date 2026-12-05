# Görev 15.3 — Kaya engelini teşhis et + "oyuncu botu" (mod 75) ile mantık hatası avı

Recep: "mantık hatalarını sen bulmanı istiyorum". Mevcut testler iç fonksiyonları çağırıyor; gerçek oyuncu gibi rastgele davranan bir bot yok. Bu görevde (A) kaya engelini teşhis edeceğiz, (B) uzun süreli rastgele oynayan, değişmezleri (invariant) denetleyen bir bot yazacağız. Bot kırmızı çıkarsa **düzeltme yapma, bulguları raporla** — yalnız (A)'daki test iyileştirmesi ve botun kendisi bu görevin kapsamı. (Bot'un bulduğu hataları sonra birlikte düzeltiriz; ama bot'un kendi bug'ı varsa onu düzelt.)

## A) Kaya testini (mod 74) sağlamlaştır + teşhis
Bulgu: `Lvl_Lake03`'te hedef kaya `SM_Granite_Rock` örnek 32 `(2027,3773,18)`; test sonu oyuncu `(1853,3775)` yani kayaya ~95 cm kala duruyor (`gapToBounds=94.9`). Çevrede (250 cm) başka foliage/actor yok (Python probe ile doğruladım), zemin düz (z≈37, su −10) → **LakeBarrier değil**. `peakZGain=93` aslında sadece zıplama tepe noktası (420²/2g ≈ 90) — metrik yanıltıcı. Rock mesh collision'ı Python ile değiştirdim (tek convex hull) ama sonuç değişmedi (aynı 94.9).
Yapılacaklar:
1. Test metriklerini düzelt: (a) `minGap` = oyuncunun **kapsül kenarı** ile kaya **bileşen bounds'u** arasındaki en küçük mesafe (tüm zaman boyunca); (b) `onTop` = oyuncu ayak Z'si kaya bounds tepesine ≤ 30 cm ve XY'si bounds içinde iken `true`; (c) bir kez zıplayıp inen "peak Z" ölçüsünü kaldır.
2. **Teşhis**: oyuncu 1.5 sn boyunca ilerleyemezse (hız < 20 cm/sn, hedef yönde girdi var), kapsülle ileri yönde `SweepMultiByChannel(ECC_Pawn)` yap ve **çarptığı bileşenin adını/sınıfını/actor'ünü/dünya konumunu/bounds'unu/`CollisionProfile`'ını/impact normal'ini** log'a yaz (`AutoTest ROCKCLIMB BLOCKER: ...`). Ayrıca kaya foliage bileşeninin ISM `GetInstanceTransform` ve `Bounds` değerlerini yaz.
3. Üç gölde de çalıştır (Lvl_Lake01/02/03) ve **BLOCKER satırlarını raporla**. Geçme koşulu: `minGap ≤ 20` VE (`onTop` oldu VEYA hedefe 60 cm'den fazla yaklaşıp kayanın diğer tarafına geçti).
4. Test kırmızı kalabilir; **sebebi raporla** (blocker kimdir?).

## B) Oyuncu botu — mod 75 PLAYBOT
Gerçek girdi yollarıyla (Enhanced Input handler'ları: `MoveInput/DoMove`, `Look`, jump, sprint, cast press/release, reel press/release, line-out, `OnInteractPressed`, menü aç/kapat, satın alma/kuşanma API'leri) **~4 dk** (oyun zamanı; `-nullrhi` headless, hızlı zaman için `t.MaxFPS` serbest) rastgele ama tohumlu (`FRandomStream(1234)`) davranır. Her haritada (Lake01/02/03) çalışır. Bot politikası (sırayla/rastgele): yürü/koş/zıpla rastgele yönde; göle/kıyıya/iskeleye/kayaya doğru yürü; rastgele güçle ve açıyla at (kıyıya, çok yakına, çok uzağa, iskele üstüne, kayaya, yukarı doğru); toplama/pay-out; balık ısırınca %70 hook; mücadelede rastgele reel/line-out; yakalayınca rastgele Sat/Kupa/Bırak; Tab menüsü aç/kapat ve rastgele sayfa/öğe satın al/kuşan (para varsa); tekne al/bin/gaz ver/in; menü açıkken at/yürü denemesi; hızlı çift tıklama; atış sırasında menü aç; mücadelede menü aç.
**Her karede denetlenen değişmezler** (ihlalde `AutoTest PLAYBOT VIOLATION [kural] details` log'u, test sonunda toplam ve kural bazlı özet):
1. Oyuncu konumu/hız sonlu (NaN yok); `Z > suZ − 150` (su altına düşmedi) ve `Z > −2000` (dünyadan düşmedi); göl duvarından dışarı çıkmadı.
2. Durum makinesi **takılı kalmaz**: `Charging` > 8 sn, `LureInFlight` > 12 sn, `FishBiting` > bite penceresi+2 sn, `Fighting` > 150 sn, `LureLanded`/`LureInWater` bot çekmediği halde > 120 sn gibi eşikler.
3. Yem: uçuşta değilken havada asılı kalmaz (karada/suda dururken yer/su yüzeyinden > 150 cm yukarıda durma yok); yem konumu sonlu; en fazla 1 aktif yem.
4. Misina noktaları sonlu; hiçbiri dünya statik geometrisi içinde değil (iskele dahil, `LineTrace` ile); uzunluk > `MaxLineLength × 1.2` değil.
5. Para ≥ 0, XP ≥ 0, envanter bir kategoride birden fazla kuşanılmış öğe yok; satın alınan tekne otomatik kuşanıldı.
6. Menü açıkken balık tutma durumu ilerlemez (atış/yürüme girdisi yutulur); menü kapalıyken `bInventoryMenuOpen=false`.
7. HUD mesajı/ipucu **sonsuza kadar** ekranda kalmaz (aynı metin > 15 sn).
8. Aynı karede `Ensure`/`checkf` (UE hatası) logu yok; `LogPikeFishing: Error` yok (bot kendi beklenen hata satırı dışında).
9. FPS (nullrhi'de oyun thread'i süresi): tek kare > 250 ms = ihlal (takılma).
10. Net: replike `bOnBoat` ile gerçek tekne bağlantısı tutarlı.
Bot bitişinde: `AutoTest: PLAYBOT OK (0 violations)` ya da `PLAYBOT FAIL n violations` + kural bazlı özet + her kuraldan **ilk 3 örnek** (konum, durum, zaman). Yeni mod 75; `docs/HEADLESS_TEST.md`'ye ekle.

## Kabul kriteri
- Derleme hatasız (editör kapalı). Mod 74 yeni metriklerle çalışıyor, BLOCKER teşhis satırları 3 gölde rapor edildi.
- Mod 75 yazıldı, 3 gölde çalıştı; **ihlal özetini** (kural → sayı → ilk örnekler) bana raporla. Bot'un çökmesi/kilitlenmesi yok. Mevcut testler (3, 53, 61, 63, 65–74) yeşil.
- Raporda: "bot X dakikalık oyun zamanında Y ihlal buldu" + kural dağılımı.

## Commit mesajı
`test: robust rock-climb metrics + blocker diagnostics, seeded player bot with invariants (mode 75) (step 15.3)`

Co-Authored-By: Claude Sonnet 5.5 <noreply@anthropic.com>
