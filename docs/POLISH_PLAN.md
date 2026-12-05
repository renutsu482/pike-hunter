# Oynanış testi sonrası düzeltme planı (Recep'in geri bildirimi, 2026-11-30)

Recep ilk kez oynadı (2 ekran görüntüsü). 12 madde geldi; **onun maddeleri öncelikli**. Bu dosya fazlara bölünmüş planı tutar. Eski "Faz 7 (cila ve Steam)" **Faz 13**'e kayar.

## Recep'in maddeleri ve nereye düştükleri
| # | Geri bildirim | Faz |
|---|---|---|
| 1, 7 | Olta tutuşu gerçekçi değil | 10 |
| 8 | Olta modeli gerçekçi olmalı | 10 |
| 2 | Balık yakalanınca yalnız kırmızı yazı, aksiyon yok | 7 |
| 3 | Drag / stamina / tension çok kötü, balık sürekli kaçıyor | 7 |
| 4 | Kullanım zor (E/Q), modern oyunlardan örnek al | 7 |
| 5 | Tab menüsü, ödül, stamina/tension tasarımı kötü; GitHub'daki popüler tasarım reposunu kullan | 9 |
| 6 | Karakter hâlâ UE karakteri | 10 |
| 9 | Balık modelleri gerçekçi olmalı | 11 |
| 10 | Suyun altına iniliyor, taşların içine giriliyor | 8 |
| 11 | Balık gelince olta esnemeli | 7 |
| 12 | Oyuna lobi/giriş ekranı | 12 |

Ekran görüntülerinden ek gözlemler (benim): HUD yazıları çok küçük; Tab menüsü başlığı taşıp kesiliyor (`p map quests journal trophies online board`), menü yarı saydam ve okunmuyor; **menü açıkken olta menünün üstünde çiziliyor**; kollar/olta çok büyük görünüyor.

## Fazlar (sıra)
### Faz 7: Balık tutma hissi (kontrol, mücadele, aksiyon, olta esnemesi)  ← önce bu
- **7.1 Yeni kontrol şeması (modern):** Sol tık basılı = **atış gücü** barı dolar, bırak = at. Sol tık basılı = **makara sar**; Sağ tık basılı = **misina bırak** (gerilimi düşürür, balık koşar); balığın yönü ekranda ok olarak gösterilir, **ters yöne fare/A-D** ile baskı = bonus (zorunlu değil); kanca için ısırmada **tek tık**. E/Q sürükleme **kalkar**: drag **otomatik** (makara/misina verisine göre). Gamepad: RT atış/sar, LT bırak, sol çubuk baskı. Referans: Fishing Planet, Call of the Wild, Ultimate Fishing Simulator.
- **7.2 Mücadele dengesi:** gerilim çubuğu (yeşil bölge), misina kopma ve kaçış **yalnızca sürekli hatada** (1.5–3 sn), balık yorulur, düşük seviyede yardım; farklı oyuncu stratejileriyle başsız dengeleme testi (yalnız sar: başlangıç olta ≥ %80 yakalar, boş durma: kaybeder, vb.).
- **7.3 Yakalama aksiyonu:** ısırma (şamandıra dalar, su sıçraması), kanca atma (olta sarsılır, kamera sarsıntısı), mücadelede balık **sudan sıçrar** (yay hareketi + sıçrama), kıyıya çekilince çırpınır, "CATCH!" vurgusu.
- **7.4 Olta esnemesi:** olta bölümlü (8 parça) ve gerilime/balık yönüne göre **bükülür**, misina gergin/gevşek görseli.
### Faz 8: Dünya düzeltmeleri ve kontrol turu
- Taş çarpışması (foliage türlerine blok profili), gölde **görünmez bekleme duvarı** (diz derinliği, iskele aralığı açık), ağaç gövdesi çarpışması, kıyı/su kenarı gezinti testi (başsız: karakteri suya doğru yürüt, Z sınırı), benim ekran görüntülü QA turum (tüm haritalar, UI sayfaları).
- **Hazır:** `Tools/ue_python/fix_world_collision.py` yazıldı (editör kapalıyken çalıştırılacak).
### Faz 9: Arayüz tasarımı (UI kiti)
- Tek tema (renk, font, panel çerçeveleri) ve **CC0 UI kiti** (Kenney UI Pack, ücretsiz/CC0; Recep'in kastettiği repo belirsiz, o seçildi, farklı bir repo kastettiyse söylesin). Tab menüsü, HUD, mücadele HUD'u (dikey gerilim ölçeri, balık yorgunluk çubuğu, mesafe), yakalama ekranı (balık kartı), ödül ekranı; 1080p'de okunur boyutlar (DPI ölçeği); menü açıkken olta/kol gizlenir.
### Faz 10: Karakter ve olta gerçekçiliği
- Elde olta: iki elle tutuş (kodla IK), atış ve makara animasyonu (prosedürel); gerçekçi olta modeli (detaylı sap, makara, halka, PBR malzeme); balıkçı karakteri (UE manken yerine: Recep Fab'dan karakter ekleyebilir; yedek: manken üstüne balıkçı kıyafeti).
### Faz 11: Balık modelleri
- Daha gerçekçi gövde (daha çok kesit, ağız, solungaç, göz), kabuk/pul malzemesi (prosedürel), tür desenleri, yüzme hareketi (WPO).
### Faz 12: Lobi ve giriş ekranı
- Ana menü (arka planda göl, kamera süzülür): Oyna, Çok oyunculu (oda kur/katıl), Ayarlar, Çıkış; çok oyunculu lobi (oyuncu listesi, hazır, göl seçimi), tekil oyuncu girişi.
### Faz 13: Cila ve Steam (eski Faz 7)
- Grafik/performans ayarları, gamepad cilası, ses ve müzik (şu an ses yok), Türkçe + İngilizce, Steamworks, mağaza sayfası, kapalı test.

## Çalışma kuralı
- **Unreal Editor açıkken** ne Cursor'un derleme/testleri ne benim Python betiklerim çalışabilir (testler editör süreçlerini kapatır). Recep oynarken beklenir; Recep editörü kapatıp "devam" der.
- Her faz sonunda tam regresyon (3, 8–50 + ağ modları), STATUS/GDD güncellemesi, push.
- Görsel kontrol: `Tools\capture_game_shot.ps1` (oyun içi) ve `capture_lake_review.py` (editör kamerası).
- Recep'e kalanlar: Fab'dan karakter/animasyon indirme (isterse), gerçek oynanış hissi kararları, Steam hesabı.

## Eklenen fikir: su altı kamerası (Recep, 2026-11-30)
Isırma anında ve mücadelede **su altı görüntüsü**: balık yaklaşır, yemi yutar, kaçmaya çalışır. Karar: **mantıklı**, şöyle yapılacak (Faz 11, balık modelleri sonrası; bir kısmı Faz 7.3'te):
- **Köşede küçük pencere (PiP)** olarak ana görüşü kesmeden (ısırma penceresi ve mücadele süresi akıyor, tam ekran sahne oyuncuyu yavaşlatır); `SceneCapture2D` yalnız yem suda ve balık varken aktif, düşük çözünürlük (≈ 480x270).
- Su altı görünümü: derinlikle mavi-yeşil sis, ışık huzmeleri, kabarcıklar; balık **yaklaşır → yemi inceler → yutar (ağız hareketi) → sarsılır**.
- Yakalama anında **1.5 sn'lik kısa vurgu** (balık sudan çıkar), atlanabilir.
- Ayar: Ayarlar menüsünde **Su altı kamerası: Kapalı / Köşe / Tam ekran vurgu** (Faz 13). Çok oyunculuda yalnız yerel görsel (ağ trafiği yok).

## İlerleme günlüğü (Claude)
- **2026-11-30 Faz 8.1 bitti:** göllerde görünmez bekleme duvarı + taş çarpışması + iskele geçidi, başsız yürüme testi (mod 52, üç harita).
- **Faz 7 bitti (7.1–7.5):** modern kontroller (sol tık sar, sağ tık misina bırak, A/D yan baskı, otomatik drag), robot oyunculu dengeleme (mod 51), gerçek girdi testi (mod 54), ısırma/sıçrama/yakalama aksiyonu, bükülen bölümlü olta, gerçek minnow/kaşık yem (iğneli), misina ekran kalınlığında çiziliyor, "Fish escaped" başlığı kayboluyor, geliştirici mesajı kalktı.
- **Gerçekçi olta (Python):** mantar tutamak, baitcaster makara (kırmızı plakalar, makara, tutamaç), tel halkalar ve bağlama ipleri.
- **Ekran görüntüsü aracı (`Tools\capture_stage_shots.ps1` + `pike.shots 1`):** 20 sahne + `report.txt`; arayüz dahil gerçek oyun görüntüsü. Bundan sonraki tüm görsel işler bununla doğrulanır.
- **Arayüz malzemeleri hazır:** `Content/UI/Fonts/` (Material Icons ikon fontu Apache-2.0, Kenney Future yazı tipleri CC0); `Saved/UIKit/kenney_ui` (CC0 UI paketi: butonlar, kaydırıcılar, 6 UI sesi) git dışı. 
- **Bilinen eksikler (ekran görüntülerinden):** balık modeli şişe gibi (Faz 11), yakalama ekranı üst üste yazılar (Faz 9), HUD'lar kaba/küçük (Faz 9), eller/karakter manken (Faz 10), su altı penceresi yok (Faz 11), ses yok (Faz 13).
- **2026-12-03 dünya gerçekçiliği 1:** ambientCG (CC0) kum/çim/çakıl/eski ahşap dokuları `Content/Lake/Ground/T_*`; `M_LakeTerrain_Simple` yerinde yeniden kuruldu (ıslak kum, çim, çakıllı göl yatağı, orman zemini), iskele artık tek tek tahtalar + kirişler + kazıklar (`M_Dock_Wood`), tüm göller + menü haritası. Betikler: `upgrade_world_materials.py`, `place_boat_docks.py`. Not: kum dokusu doğası gereği yumuşak; sonraki adım su, ağaç/ot yoğunluğu, sis/ışık.
- **2026-12-04 Water eklentisi (Recep istedi, öncelik 1):** UE `Water` eklentisi açıldı (`PikeHunter.uproject`, Experimental 0.1). Her göl haritasında + menü haritasında `PikeWaterZone` (AWaterZone, genişlik 3.4 x göl yarıçapı, 2048 su bilgisi dokusu) ve `PikeWaterLake` (AWaterBodyLake, 40 noktalı spline = arazinin gerçek su çizgisi). Arazi `BP_LakeTerrain` (StaticMeshActor + WaterTerrainComponent) oldu, su derinliği/kıyı karışımı/köpük arazi yüksekliğinden geliyor. Eski `LakeWater` (BP_FishingWater) görünmez, yalnız yem/balık hacmi. Materyal: `Content/Lake/MI_LakeWater` (Water_Material_Lake örneği, Nordik koyu teal, kıyı maskesi ofseti −3). Betikler: `build_water_bodies.py` (render gerektirir: `Tools\run_ue_python_render.ps1`, çünkü su bilgisi meshleri yalnız render edebilen editörde üretilir), `tune_water.py` (parametre ayarı), `probe_water*.py`. Dersler: (1) zone boyutu küçükse su güney kıyıda düz bir çizgiyle kesiliyor; (2) ilk açılışta Water shaderları uzun derleniyor; (3) komut satırı (commandlet) modunda su meshi üretilmez. FPS: 101 (GPU 8.5 ms, önceki ≈ 113). Testler: mod 3 (Landed 39.0 sn / +21 coins +67 xp), 51–54, 60, net 2/5 geçti.
- **2026-12-04 su altı penceresi Water uyumu (11.3, commit `dff2643`):** kamera yemin yanında yüzeyin altında, aşağı eğimli; yakalamanın kendi PostProcess'iyle teal ton, bulanıklık, vinyet; askıda parçacıklar; `UnderwaterCapture` template-mismatch ensure'ı giderildi (log'da 0 ensure). Claude kontrolü: `s35–s38` PNG'lerinde pencere teal su altı + balık gösteriyor. Not: pencere hâlâ küçük (480×270 köşe), yüzey çizgisi/dip detayı az; oyuncu geri bildirimine göre ayarlanır.

## Faz 14: Gerçekçilik turları (Recep, 2026-12-04: "oyunu daha realistic yap, olta atarken geri gitmeli")
Kural: sunucu yetkili mantık ve mod 3 değişmezi (`Landed 39.0 sn`, `+21 coins +67 xp`) bozulmaz; yenilikler önce kozmetik.
- **14.1 (bitti, `f7c45e4`; s39 geri sallanma çok sert: kol ekranın üçte birini kaplıyor, pitch 38° → ≈ 28°, geri −14 → −10 cm ayarı 14.2 ile; s40 yem olta ucunda):** atış dinamiği: şarjda olta geri/yukarı, bırakışta ileri kırbaçlama + sönümlü salınım, kamera tepmesi, yem olta ucundan çıkış, uçuşta hat sarkması, suya girişte sıçrama + dalga halkası + batıp çıkma. Test: mod 62, `s39_cast_backswing`, `s40_cast_whip`.
- **14.2 (bitti, `c1c88f0`; doğrulandı: mod 60 geçti, s37/s39/s40 kareleri: misina ince, geri sallanmada olta ucu görünür; kalan: kol modeli düz boru, misina havada turuncu görünüyor):** atış menzili/misina/havada asılı yem/sakin ses. Eski plan:  yürüyüş/hareket (ivmelenme, durma mesafesi, iniş sarsıntısı, ayak sesi senkronu), olta toplama (reel) animasyonu: makara dönüşü, yemin sudan çıkışı, yemin suda sürüklenme/batma profili (kozmetik).
- **14.2b (bitti, 2026-12-05): bitki örtüsü.** `Tools/ue_python/build_vegetation.py`: rüzgârla sallanan çim tutamları (2 tür), kıyıda kamış, çiçekler (3 renk); 4 haritada (lake_01/02/03/menü) foliage ile ~12 bin çim + ~2 bin çiçek + ~380 kamış kümesi, oyuncu başlangıcı çevresinde yoğun çayır. `M_Veg_Wind` (WPO, `WindAmp`); materyalde `used_with_instanced_static_meshes` şart, yoksa oyun varsayılan materyali kullanır. Dikkat: stage shot aracı çekim sırasında Lake 02'ye geçer, kareyi incelerken hangi haritada olduğuna bak. FPS lake_01 1080p ≈ 11 ms (~91 FPS). Testler: mod 3 (59.4 sn), 51–54, 60, 61, 62–64 geçti. `build_lake_level.py` yeniden çalıştırılırsa foliage silinir; sonra `build_vegetation.py` tekrar çalıştırılmalı.
- **14.3 (bitti, `ee5df16`):** dönen makara bobini/kolu (`SM_Rod_ReelCrank`, mod 65), misina rengi yalnız `Fighting` + gerçek gerginlikte. Kol modeli inceltildi (`3f4b06f`).
- **14.4a (bitti, `8c85ccf`):** yürüyüş hissi: MaxWalkSpeed 340, ivme 900, fren 1100, zıplama 380, kafa sallanması, iniş sarsıntısı, 150 cm adım sesi (mod 66 WALKFEEL).
- **14.5a (bitti, `04d1371`, 2026-12-05):** UI taşma/kırpılma düzeltmeleri (envanter kartları, pause kartı, yakalama rozeti). Kıyıya çakıl + odun (`e19a24b`). Geniş regresyon: modlar 3, 51–66 geçti; lake_01 1080p 9.5 ms (~105 FPS).
- **14.6 (bitti, `4c6f9c7`, 2026-12-05):** Balık davranışı: duraklayan/S-şekilli yaklaşma, hıza bağlı kuyruk, yemi dürtme (feint), patlayıcı saldırı, burst kaçış, mücadelede yan kaçışlar + kuyruk çırpma + baş sallama, fiziksel zıplama (süre=2√(2H/g), teğet pitch, kıvrım). Mod 67 FISHBEHAVIOR OK; mod 3 `Landed 59.4 sn` +67 xp; mod 61 OK.
- **14.7 (bitti, `73065b0`, 2026-12-05):** Grafik ayarları (Graphics/Audio sekmeleri): kalite, pencere modu, çözünürlük, VSync, FPS sınırı, gölge, bitki, görüş mesafesi, AA, render ölçeği, varsayılana dön. Mod 68 GRAPHICS OK; menü ekran görüntüsünde (`m03_settings`) taşma yok, kaydırma çubuğu var.
- **14.8 (bitti, 2026-12-05):** İngilizce + Türkçe yerelleştirme: Gather/Export/Import/Compile pipeline (`Tools/gather_localization.ps1`), `Content/Localization/PikeHunter` (`en`/`tr` locres+PO), Ayarlar→Language satırı, `pike.lang tr|en`, ilk açılışta sistem dili TR ise tr. Mod 69 LOCALIZATION OK; regresyon 3/57/60/61/67/68 yeşil.
- **14.8 (bitti, `ed5ab05`, 2026-12-05):** Türkçe/İngilizce dil desteği: GatherText hattı (`Tools/gather_localization.ps1`), 419 metin çevrildi, Ayarlar'da Dil satırı, `pike.lang tr|en`. Mod 69 LOCALIZATION OK. 48 ekran görüntüsü Türkçe modda da taşmasız (`ui=uiOK`). Not: `pike.lang` test sonrası kullanıcı ayarında `Culture=tr` bırakabilir (ben sildim).
- **Geniş regresyon (2026-12-05, 14.8 sonrası):** modlar 3, 51–59, 61–69 hepsi OK (60 Cursor'da OK). FPS (GTX 1660 Ti, lake_01 1080p): ayar yokken 9.5 ms (~105 FPS); ilk açılış varsayılanı Yüksek (sg=2) 11.65 ms (~86 FPS); Epik (sg=3) 12.4 ms (~80 FPS). Hepsi 60 FPS üstü. Çimen uç rengi limon yeşilinden doğal yeşile çekildi.
- **14.9 (bitti, `fab2506`, 2026-12-05):** Yem/misina su etkileşimi: suya düşüş splash, yumuşak batma, toplarken V iz, yem salınımı, misina su girişi halkaları, sakin bekleme halkası. Mod 70 LUREWATER OK; mod 3 `Landed 59.3 sn`; FPS 11.7 ms (Yüksek varsayılan, değişmedi).
- **Ağaç rüzgârı:** kontrol edildi, ladin paketinin kendi rüzgâr animasyonu zaten var (`PN_WindAnimation`, MPC `PN_WindParameters` WindStrength=1) → ek iş yok. Steam adımları `docs/STEAM_SETUP.md` içinde (AppID Recep'ten gelmeli).
## Faz 15 — Hata ayıklama (debug) turu (2026-12-05, Recep kararı: ÖNCE DEBUG, sonra özellik)
Recep'in oynarken bulduğu hatalar + benim mantık taramam. Her hata için: önce test (kırmızı), sonra düzelt (yeşil), regresyon.
- [x] **15.1** Makara kendiliğinden dönüyor → kol sadece oyuncu çevirince, bobin atışta serbest döner (mesh bölündü: `SM_Rod_ReelSpool` + `SM_Rod_ReelCrank`). Kıyıya/sığ suya atınca balık hemen geliyor → derinlik/kıyı mesafesi mantığı (mod 71). Koşma çok yavaş → yürüme 520, Shift koşu 820 (mod 66).
- [x] **15.2** (`f516556`) Satın alınan tekne otomatik kuşanılıyor, iskelede "[E] Tekneye bin" ipucu (mod 72); misina dünya geometrisine kırpılıyor (mod 73); adım yüksekliği.
- [x] **15.3** (`fe5ca50`) Kaya engeli teşhisi + oyuncu botu (mod 75, 20 tohumlu rastgele oyuncu + değişmezler).
- [x] **15.4** (`e34ab04`) Kaya hayalet duvarı: GameMode her kaya için en az 280 cm'lik gizli küp proxy koyuyormuş → kaldırıldı, kaya boyutunda basık küre (yalnız pawn) ile değişti; mod 74 üç gölde yeşil. Bot bulguları: şarj/uçuş takılması (mid-tick StateAge), void/underwater kurtarma.
- [x] **15.5** (`b6f7b74`) Lake01'de yüksek arazi "güvenli zemin" sayılıp kurtarma döngüsü → güvenli nokta kuralı (Z bandı, yürünebilir, destek izi, derinlik ≤100), 3× kurtarma → PlayerStart, derin suda geri itme. Mod 75: Lake01×3 + Lake02 + Lake03 = 0 ihlal (bağımsız doğrulandı: Lake01 OK).
- [ ] **15.6** (A) Mod 64 CALMAUDIO kırık: `GetDistanceToWaterCm` AFishingWater AABB'sine bakıyor, kutu tüm haritayı kaplıyor → uzakta da dalga sesi. Gerçek kıyı mesafesi. (B) Menü modernleştirme (tam yükseklik sol panel, büyük başlık/düğmeler, geniş ayarlar + slider, oyun içi menü aynı stil). Cursor çalışıyor.
- [ ] **15.7** Gerçekçi asset değişimi (`docs/ASSET_PLAN.md`): HDRI gökyüzü, zemin PBR, kaya, ahşap/iskele, ölü ağaç; balık modelleri/dokuları (Fab paketi ücretli, alınmadı → prosedürel iyileştirme).
- [ ] **15.8** Mantık taraması (Claude): uç durumlar (hızlı tıklama, menüde atış, harita değiştirme, tekneden atış, çok oyunculu), log uyarıları, yeni testler.
- **Kalan fikirler:** ışık/sis/gölge ince ayarı, balık modelleri/animasyon, ses (çok hafif dalga) kontrolü, kol modeli.
- **14.3 (eski plan):** balık davranışı: yaklaşma/sıçrama/direnç animasyonu ve kuyruk suyu sıçratması, mücadelede olta/ellerin yük tepkisi, balığı çekerken su köpüğü.
- **14.4:** dünya: rüzgârla ağaç/ot sallanması, su kenarında ıslak iz, gün ışığı/sis/gölge kalitesi, gölge ve yansıma ayarları (Lumen kapalı bütçesiyle), kuş/böcek sesleri.
- **14.5:** malzeme/asset gözden geçirme: olta/makara/yem/el modelleri PBR, kayıp kenar yumuşatma, LOD.
- Araç notu: Epic'in resmi "Unreal Engine Skills" eklentisi (kullanıcı kuruyor, MCP ile editör kontrolü) kuruluysa yalnız editör kapalıyken değil, Recep açıkça isterse kullanılır (CLAUDE.md: Recep'in bilgisayarını kontrol etme yok; editöre MCP bağlanması ayrı karar).
