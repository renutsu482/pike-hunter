# Başsız (headless) balık tutma testi

Unreal Editor kapalıyken çalıştır. Harita: `Lvl_Lake01` (oyuncu güney kıyıda, +Y'ye bakar; tam güçte yem suya düşer).

## Ağ testi (iki süreç, listen server + istemci)

Editör kapalı. Port **7777**. Host ve istemci ayrı `UnrealEditor.exe -game -nullrhi` süreçleri; her biri `pike.net.autotest N` çalıştırır ve log'a `NetTest: ...` yazar. İkisinde de sonda `NetTest: DONE` olmalı.

```powershell
& .\Tools\run_net_test.ps1 -Mode 1
# gerekirse: -TimeoutSec 240  -Map /Game/Lake/Lvl_Lake01  -Clients 1  -Port 7777

& .\Tools\run_net_test.ps1 -Mode 2 -Clients 2
# gerekirse: -TimeoutSec 300  -Map /Game/Lake/Lvl_Lake01  -Port 7777

& .\Tools\run_net_test.ps1 -Mode 3
# gerekirse: -TimeoutSec 240  -Map /Game/Lake/Lvl_Lake01  -Clients 1  -Port 7777

& .\Tools\run_net_test.ps1 -Mode 4 -Sessions
# gerekirse: -TimeoutSec 240  -Map /Game/Lake/Lvl_Lake01  -Clients 1  -Port 7777
# -Sessions: host ?listen'siz, istemci IP'siz başlar; oturum HostSession/Find/Join ile kurulur.

& .\Tools\run_net_test.ps1 -Mode 5 -Clients 3 -TimeoutSec 420
# 1 host + 3 istemci; kopma sonrası betik `net_client_reconnect.log` açar.

& .\Tools\run_net_test.ps1 -Mode 6
# gerekirse: -TimeoutSec 240  -Map /Game/Lake/Lvl_Lake01  -Clients 1  -Port 7777

& .\Tools\run_net_test.ps1 -Mode 7 -Clients 2 -TimeoutSec 240
# canlı turnuva: host + 2 istemci

& .\Tools\run_net_test.ps1 -Mode 8 -Clients 2 -Sessions -Map /Game/Menu/Lvl_MainMenu -TimeoutSec 300
# ana menü lobisi: CreateRoom / Find+Join / Ready / Start → Lvl_Lake01
```

Loglar: `PikeHunter\Saved\Logs\net_host.log`, `net_client1.log` (, `net_client2.log` / `net_client3.log`, mod 5'te ayrıca `net_client_reconnect.log`).

Modlar:
- `pike.net.autotest 1` = **BASIC** — iki `APikeHunterCharacter` + iki PC; zaman/hava senkronu (host `8.0` + `rain`, istemci ≤10 sn); uzak pawn hareketi (≤150 cm / 5 sn); uzak pawn'da HUD/girdi yok; istemci `ToggleBoat` → `Server_ToggleBoat` (uzaksa red, iskele+tekne hazırsa biner, `ABoat` + `RiderPawn` replike; istemci `RiderPawn` için en çok 5 sn bekler). Beklenen: her iki logda `NetTest: BASIC OK` ve `NetTest: DONE`, `FAIL` yok.
- `pike.net.autotest 2` = **NET FISHING** — 1 host + 2 istemci (`-Clients 2`); C1 (fisher) istemciden atış → host ısırma/land → C1 Sell; C2 yemi görür, fight alanları OwnerOnly (gizli); C2 C1'in `RodBendQuantized` (>0) ve `Multicast_FishJump` (`AFishJumpActor`) olayını görür; C2 `splash_lure`/`splash_big` sayaçlarını artırır (yeni RPC yok), C1 menü UI seslerini çalmaz; çift `ALure` izolasyonu; C1 profili artar, C2 değişmez. Beklenen: üç logda da `NetTest: NET FISHING OK` ve `NetTest: DONE`, `FAIL` yok.
- `pike.net.autotest 3` = **NET PROFILE** — 1 host + 1 istemci; istemci `-PikeNetSeed=3` ile bağlanmadan önce `AutoTest_Net_Client` yazar (Money 500, Xp 3000, `boat_rowboat` + starter'lar, bir tür kaydı, bir görev ilerlemesi). İstemci kaydı host'a parçalı yükler; host doğrular → `bProfileReady`, host kendi profili varsayılan kalır. Host istemci pawn'ına ödül uygular; istemci ≤10 sn içinde kendi slotunda güncel Money/Xp görür. İkinci (kötü) yükleme reddedilir; host `AutoTest_Net_Host` slotunda istemci verisi yoktur. Beklenen: her iki logda `NetTest: NET PROFILE OK` ve `NetTest: DONE`, `FAIL` yok. HUD'da hazır olana kadar `Profile syncing`.
- `pike.net.autotest 4` = **SESSION** (`-Sessions`) — `UPikeSessionSubsystem` + OnlineSubsystem **Null (LAN)**. Host `HostSession("TestRoom", 4, true)` → harita `?listen` ile yeniden açılır; istemci ~10 sn sonra `FindSessions` (en çok 60 sn, 3 sn aralık), `TestRoom` + `bVersionOk` + `MaxPlayers==4` → `JoinSession` → `InSession`, 2 karakter; istemci `LeaveSession` → `Offline`, host `Hosting` kalır (`GetNumPlayers()==1`). Birim: `PikeClampMaxPlayers` / `PikeIsVersionCompatible`. Beklenen: her iki logda `NetTest: SESSION OK` ve `NetTest: DONE`, `FAIL` yok. Elle: `pike.net.host [Ad]`, `pike.net.find`, `pike.net.join <i>`, `pike.net.leave`. Tab → Online sayfası (Q/E).
  - **Null LAN aynı makine:** Windows UDP broadcast (`255.255.255.255`) aynı süreçler arası genelde iletilmez; host ayrıca `Saved/PikeLanBeacon.txt` yazar (`127.0.0.1:port`), istemci `FindSessions` sonucuna bunu birleştirir. Gerçek LAN / Steam'de OSS sonucu yeter.
- `pike.net.autotest 5` = **NET FOUR** — 1 host + 3 istemci (`-Clients 3`, `-TimeoutSec 420`). Her istemci `-PikeNetClient=N` ile ayrı slot (`AutoTest_Net_Client`, `_2`, `_3`), `-PikeNetSeed=5` ile Money 500 / Xp 3000. Eşzamanlı atış (3 yem); C1 Sell, C2/C3 iptal; iki istemci aynı iskeleye biner (`Server_SetBoatInput`); C3 `DONE` + `RECONNECT NOW` + `quit` → betik aynı indeksle `-PikeNetReconnect=1` açar; host `GetNumPlayers` 3→4; host `Server_TravelToLake(lake_02)` (herkes geçer, profiller korunur); `PreLogin` dolu oda `"Room is full"`. Beklenen: host + 3 istemci + reconnect loglarında `NetTest: NET FOUR OK` ve `NetTest: DONE`, `FAIL` yok.
- `pike.net.autotest 6` = **NET BOARD** — 1 host + 1 istemci; host sunucuda istemci adı için `SubmitVerifiedCatch` (pike 83.4 cm); istemci `Server_RequestLeaderboard(best_length_pike)` → `Client_ReceiveLeaderboard` ile kendi satırını (`bIsLocalPlayer`) görür; istemcide doğrudan `SubmitVerifiedCatch` reddedilir. Beklenen: her iki logda `NetTest: NET BOARD OK` ve `NetTest: DONE`, `FAIL` yok. Tablolar `Saved/Leaderboards/AutoTest/` altında (gerçek `Saved/Leaderboards/*.json` dokunulmaz).
- `pike.net.autotest 7` = **NET TOURNAMENT** — 1 host + 2 istemci (`-Clients 2`); kısa zamanlayıcı (geri sayım 3 sn, süre 20 sn, bitiş 10 sn). İstemci `Server_StartTournament` reddedilir (`Idle`); host başlatır → `Countdown`→`Running` (replike); host `RecordVerifiedCatch` ile skorlar (host 240, C1 100, C2 190); ikinci start reddedilir; `Finished` kazanan host + ödül (500/300 ve +50), bir kez; sezon puanı kazanan **+50** / katılımcı **+10**; `Idle` sonrası yeniden start. Beklenen: üç logda `NetTest: NET TOURNAMENT OK` ve `NetTest: DONE`, `FAIL` yok.
- `pike.net.autotest 8` = **LOBBY** (`-Sessions`, harita `/Game/Menu/Lvl_MainMenu`, `-Clients 2`) — host `CreateRoom("TestRoom", 3, lake_01)` (UI ile aynı API); istemciler `Find`+`Join`; `ALobbyState` üç süreçte aynı (ad/seviye/host); istemci `SetReady`; host dışı `Server_StartGame`/`Server_SetLake` reddedilir; hepsi hazır → `Start` → `Lvl_Lake01`, pawn + `bProfileReady`. Beklenen: üç logda `NetTest: LOBBY OK` ve `NetTest: DONE`, `FAIL` yok.

**Steam (Faz 7, yalnız yapılandırma):** `OnlineSubsystemSteam` eklentisini aç, `DefaultEngine.ini` içinde `DefaultPlatformService=Steam` + Steam AppID; oturum kodu aynı kalır (`bLan=false` ile internet araması). Bu görevde Steam **etkin değil**.

Kayıt: net autotest açıkken yuvalar `AutoTest_Net_Host` (listen server) / `AutoTest_Net_Client` (+ `_2` / `_3` mod 5). Gerçek `Profile.sav` dokunulmaz. `pike.fishing.autotest` altyapısından ayrıdır. Her oyuncunun profili kendi diskindedir; host oyun içi sonucu doğrular ve istemciye anlık görüntü yollar.

Not: süreçler bazen geç açılır; zaman aşımı için `-TimeoutSec 240` (mod 1/3/4) / `300` (mod 2) / `420` (mod 5) kullan. Host `DONE`'u istemci ayrıldıktan (veya kısa beklemeden) sonra yazar; istemci `DONE` sonrası `quit` eder.

## Komut (PowerShell)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 2"
```

Modlar:
- `pike.fishing.autotest 1` = otomatik atış, ısırınca tepki yok → balık kaçar, `DONE`
- `pike.fishing.autotest 2` = otomatik atış + iğne takma → `Fight started`, `DONE` (mücadeleye girince biter)
- `pike.fishing.autotest 3` = iyi oyuncu botu (makara + drag ~0.7) → `Landed` → yakalama ekranı → otomatik **Sell**, sonra `DONE` (karar sonrası `AutoTest_Profile` kaydı)
- `pike.fishing.autotest 4` = pasif (makara yok, drag 0.4) → beklenen `Fight result: FishLost`, sonra `DONE`
- `pike.fishing.autotest 5` = sert (makara sürekli, drag 1.0) → beklenen `Fight result: LineBroken`, sonra `DONE`
- `pike.fishing.autotest 6` = iyi oyuncu botu (mod 3 ile aynı) → `Landed` → yakalama ekranı → otomatik **Release**, sonra `DONE`
- `pike.fishing.autotest 7` = iyi oyuncu botu (mod 3 ile aynı) → `Landed` → yakalama ekranı → otomatik **Trophy**, sonra `DONE`
- `pike.fishing.autotest 8` = savaş yok; sabit sahte balıklarla fiyat/XP, satışla seviye, trofe kapasitesi → `ECONOMY OK`, sonra `DONE`
- `pike.fishing.autotest 9` = savaş yok; deterministik sat/trofe → kaydet → belleği sıfırla → yükle → `SAVELOAD OK` (slotu **silmeden** bırakır)
- `pike.fishing.autotest 10` = savaş yok; **ayrı süreçte**, mod 9'un bıraktığı `AutoTest_Profile` ile kalıcılık → `PERSIST OK`
- `pike.fishing.autotest 11` = savaş yok; katalog / grant / equip / v1 migration → `INVENTORY OK` + `MIGRATION OK` (slotu **silmeden** bırakır; `rod_trail` + `reel_smooth` kuşanılmış)
- `pike.fishing.autotest 12` = savaş yok; **ayrı süreçte**, mod 11'in bıraktığı envanter kalıcılığı → `INVENTORY PERSIST OK`
- `pike.fishing.autotest 13` = savaş yok; 2000 sahte yakalama ile tempo (pacing) simülasyonu → `PACING OK`
- `pike.fishing.autotest 14` = savaş yok; mağaza satın alma doğrulama → `SHOP OK` (slotu **silmeden** bırakır; `lure_jerkbait` sahip+kuşanılmış)
- `pike.fishing.autotest 15` = savaş yok; **ayrı süreçte**, mod 14'ün bıraktığı mağaza kalıcılığı → `SHOP PERSIST OK`
- `pike.fishing.autotest 16` = savaş yok; saf simülasyon: starter / mid / pro donanımda 200'er mücadele → `TACKLE OK`
- `pike.fishing.autotest 17` = mid donanım kuşan → atış + ısırma + hook → canlı çarpan doğrulama → `TACKLE LIVE OK`, sonra `DONE`
- `pike.fishing.autotest 18` = perch zorla + iyi bot → `Landed` (8–35 sn) → `Catch: European Perch ...` → **Sell** → `DONE`
- `pike.fishing.autotest 19` = zander zorla + iyi bot → `Landed` (20–50 sn) → `Catch: Zander ...` → **Sell** → `DONE`
- `pike.fishing.autotest 20` = savaş yok; yem tür seçimi yüzdeleri + tür sayaçları/rekorlar/trofe ağırlık → `SPECIES OK` (slotu **silmeden** bırakır)
- `pike.fishing.autotest 21` = savaş yok; **ayrı süreçte**, mod 20'nin bıraktığı tür istatistikleri → `SPECIES PERSIST OK`
- `pike.fishing.autotest 22` = savaş yok; göl kataloğu / tür süzme / ValidateTravel / Map menü / LastLakeId → `LAKE OK` (slotu **silmeden** bırakır; `LastLakeId=lake_02`)
- `pike.fishing.autotest 23` = savaş yok; **ayrı süreçte**, mod 22'nin bıraktığı `LastLakeId` → `LAKE PERSIST OK`
- `pike.fishing.autotest 24` = savaş yok; gün/gece matematiği + hava kataloğu + `ATimeWeatherActor` çalışma zamanı → `WEATHER OK`
- `pike.fishing.autotest 25` = savaş yok; zaman/hava replikasyon bayrakları + saat sapma yumuşatma → `WEATHER NET OK`
- `pike.fishing.autotest 26` = savaş yok; tür aktivite matematiği (saat/hava) + göl ortalaması + tür seçim payları → `ACTIVITY OK` (aktivite yalnızca bu modda ve 27'de açık; diğer modlar çarpan 1.0)
- `pike.fishing.autotest 27` = savaş yok; canlı `ScheduleBite` aktivite bekleme çarpanı + HUD rating (12:00/clear vs 06:00/cloudy) → `ACTIVITY LIVE OK`
- `pike.fishing.autotest 28` = savaş yok; 5 tür + göl tabloları + doğal yem ilgisi/satın alma/kayıt → `SPECIES5 OK`
- `pike.fishing.autotest 29` = savaş yok; carp/catfish saf mücadele sim (starter/pro, 200'er) → `FIGHTSIM OK`
- `pike.fishing.autotest 30` = savaş yok; canlı `SelectSpeciesForBite` (boilie → carp çoğunluk; spoon dağılımı değişir) → `SPECIES5 LIVE OK`
- `pike.fishing.autotest 31` = savaş yok; saf simülasyon bite-off (pike/zander/diğer × leader_mono/fluoro/steel, 300'er) → `BITEOFF OK` (autotest'te bite-off yalnız bu modda açık; 1–30 risk 0)
- `pike.fishing.autotest 32` = savaş yok; Leader katalog / MergeStats ToothProof / satın alma / v4→v5 migration → `LEADER OK` (slotu **silmeden** bırakır; `leader_steel` sahip+kuşanılmış)
- `pike.fishing.autotest 33` = savaş yok; **ayrı süreçte**, mod 32'nin bıraktığı leader kalıcılığı → `LEADER PERSIST OK`
- `pike.fishing.autotest 34` = savaş yok; görev kataloğu / günlük seçim / olay / gün değişimi / v5→v6 / Quests menü → `QUEST OK` (slotu **silmeden** bırakır; quest sistemi yalnız 34–35'te açık)
- `pike.fishing.autotest 35` = savaş yok; **ayrı süreçte**, mod 34'ün bıraktığı görev durumu → `QUEST PERSIST OK`
- `pike.fishing.autotest 36` = savaş yok; Journal/Trophies sayfaları, `SpeciesRecords` replike dizi, trofe satışı (çift Enter onayı) → `JOURNAL OK`
- `pike.fishing.autotest 37` = savaş yok; göle özel hava ağırlıkları (`PickNext(lake)`) + `LastLakeId` senkronu → `LAKEWEATHER OK` (her haritada)
- `pike.fishing.autotest 38` = savaş yok; **yalnız `Lvl_Lake02`** (yanlış harita veya harita yoksa `LAKE02 SKIP`, başarısız sayılmaz) → `GetCurrent=lake_02`, başlangıç hava `fog`, spoon tür karışımı, PlayerStart + `FishingWater` → `LAKE02 OK`
- `pike.fishing.autotest 39` = savaş yok; **yalnız `Lvl_Lake03`** (yanlış/yoksa `LAKE03 SKIP`) → `GetCurrent=lake_03`, perch yok, `bait_deadfish` ile catfish > %35, hava `clear`, `FishingWater` → `LAKE03 OK`
- `pike.fishing.autotest 40` = savaş yok; Boat katalog / mağaza / v6→v7 + v4 migration / menü → `BOAT OK` (slotu **silmeden** bırakır; `boat_motor` sahip+kuşanılmış)
- `pike.fishing.autotest 41` = savaş yok; **ayrı süreçte**, mod 40'ın bıraktığı tekne kalıcılığı → `BOAT PERSIST OK`
- `pike.fishing.autotest 42` = savaş yok; saf `FBoatSim` (hızlanma / sürüklenme / fren / dönüş / dairesel göl) → `BOATSIM OK`
- `pike.fishing.autotest 43` = savaş yok; canlı iskele binme / sürüş / kıyı sekme / atış kuralı / inme / travel Busy → `BOAT OK` (geçici dock; kalıcılık yok)
- `pike.fishing.autotest 44` = savaş yok; **yalnız `Lvl_Lake03`** (yanlış/yoksa `ZONE SKIP`) → `FindOffshoreZone` birimi + tür/boy örnekleme + tekneden yem → `ZONE OK` (açık su bölgeleri autotest'te yalnız bu modda etkili)
- `pike.fishing.autotest 45` = savaş yok (sayılar etkilenmez); `URodBendComponent` (FP/TP, 9 mesh), misina (16 parça, uç = `GetTipWorldLocation`), yem float/spoon, 5 tür `AFishVisual` ölçek + karar sonrası yok → `VISUAL OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 46` = savaş yok; `FCatchValidator` birim testleri (Ok / tür / göl / boy / ağırlık / süre / aralık / rate / öncelik) + canlı `bVerified` ile `BestLengthBySpecies` kapısı → `VALIDATOR OK` (harita gerekmez; autotest'te süre/rate kuralları kapalı, mod 46 canlı bölümü `bEnforce` ile açar)
- `pike.fishing.autotest 47` = savaş yok; tür başına liderlik tablosu (yerel JSON `Saved/Leaderboards/AutoTest/`), sıralama/güncelleme/50 sınırı/kalıcılık/bozuk JSON, doğrulanmış Sat → tahta, doğrulanmamış girmez, Null → yerel arka uç, Tab **Boards** (8. sayfa, 5 tür sekmesi) → `BOARD OK` (`Lvl_Lake01`; gerçek `Saved/Leaderboards/*.json` ve `Profile.sav` dokunulmaz). Steam `WriteLeaderboards`/`ReadLeaderboardsAroundRank` **sınanmadı** (iskelet + log).
- `pike.fishing.autotest 48` = savaş yok; `FTournamentScoring` birim (en iyi 3, sıfır/negatif yok, eşitlik, `ComputeRewards` 500/300 ve 50) → `TOURNAMENT OK` (harita gerekmez).
- `pike.fishing.autotest 49` = savaş yok; haftalık meydan okuma / öne çıkan tür / 4 haftalık sezon (`FEventSchedule`, `UEventCatalog`, `UEventComponent`), `pike.event.utc_override`, SaveVersion **8**, Tab **Events** (9. sayfa), 5.3 yükleme doğrulaması → `EVENTS OK` (`Lvl_Lake01`; slotu **silmeden** bırakır)
- `pike.fishing.autotest 50` = savaş yok; **ayrı süreçte**, mod 49'un bıraktığı etkinlik kalıcılığı (`pike.event.utc_override` = epoch+3600) → `EVENTS PERSIST OK`
- `pike.fishing.autotest 51` = modern mücadele dengesi (saf sim): her tür × alfa {0.3,0.6,0.9} × 300 tohum × Idle/ReelOnly/Smart/Panic botları, seviye 1 ve 10 `Assist`; sonra canlı SmartBot (LMB-eşdeğeri Reel / LineOut / SidePressure) → Landed → Sell → `BALANCE OK` + `MODERN LIVE OK`. Eski modlar `bModern=false` (sayılar aynı).
- `pike.fishing.autotest 52` = savaş yok; yürüme/çarpışma: göle 8 yön × 25 sn, en yakın 12 kaya, iskele çıkışı, Visibility+atış (yem suya + ısırma), tekne hız > 250 → `WALK OK` (üç haritada: `Lvl_Lake01` / `02` / `03`)
- `pike.fishing.autotest 53` = savaş yok (sayılar etkilenmez); yakalama aksiyonu: bükülen olta (`Tension01`/`Kick`/`GetTipWorldLocation`, uç düşüşü **10–35 cm** @ gerilim 1.0, `MaxBendDeg=3.2`), ısırma işareti, kanca kick+kamera sarsıntısı, `AFishJumpActor`, `CAUGHT!` / `Fish escaped` / `Line snapped` başlıkları, efekt havuzu ≤8 halka / ≤40 damla → `ACTION OK` (`Lvl_Lake01`; `bModern` fark etmez)
- `pike.debug.messages` = 0 (varsayılan): `AddOnScreenDebugMessage` kapalı; 1 = geçici cast/ısırma debug yazıları
- `pike.fishing.autotest 54` = **gerçek girdi** (`APlayerController::InputKey`); FishingComponent API çağrılmaz. LMB 0.8 sn şarj → atış → kısa ısırma (2 sn) → LMB kanca → SmartBot (LMB/RMB/A/D) → ≤90 sn `Landed` → `CAUGHT!` → F sat → `Fish escaped` başlığı 3 sn sonra kaybolur (iki kez) → `INPUT OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 55` = savaş yok; UI kiti: `FPikeUITheme::GetUIScaleForHeight` (720/1080/1440/2160), `IconGlyph` (`phishing`/`set_meal`/`savings` kod noktaları; bilinmeyen → boş), keycap klavye/gamepad etiketleri, bar 0/1 sınırları, mücadele HUD görünürlüğü (Idle yok; Fighting var; bitince ≤0.6 sn) → `UI KIT OK` (`Lvl_Lake01`; nullrhi'de FightHUD yoksa görünürlük atlanır)
- `pike.fishing.autotest 56` = savaş yok; yakalama kartı: durum makinesi (Hidden→Entering→Open→Exiting→Hidden), Sell/Trophy/Release ödül sayıları eski formüllerle aynı, trofe doluyken Trophy satırı kapalı + karar reddi, Sell sonrası Idle, seviye açılanlar (`RequiredLevel`/`MinLevel`: Lv3 Rowboat, Lv5 Misty Lake), görev toast kuyruğu (2 toast sırayla) → `CATCH CARD OK` (`Lvl_Lake01`; nullrhi'de CatchHUD yoksa kart SM atlanır)
- `pike.fishing.autotest 57` = savaş yok; menü UI (adım 9.3 yeniden tasarım): menü aç/kapat (Tab, balık tutarken kilitli), 9 sayfa gezinme, ekipman kategorileri, rozetler (EQUIPPED / OWNED / LOCKED), yem karşılaştırma (cast compare), kilitli öğe (`LevelTooLow`) ve yetersiz coin (`NotEnoughCoins`) reddi, kuşanma (equip) → `MENU UI OK` (`Lvl_Lake01`; nullrhi'de menü widget'ı yoksa görsel kontroller atlanır)
- `pike.fishing.autotest 58` = savaş yok; birinci şahıs eller (`SM_FP_Hand_R/L` olta kökünde, dünya dönüşümü farkı ≤0.1 cm), `FirstPersonMesh` render kapalı ama `head` soketi geçerli, menüde eller gizli, nefes ofseti sınırlı, `ViewBobScale=0` → ofset 0, hız 0'da yürüyüş Y sallanması ~0 → `HANDS OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 59` = savaş yok (eski sayılar etkilenmez); ses alt sistemi: **30** SoundWave yolu yüklenir (3 yeni `amb_wave_lap` dahil), menü/atış/ısırık/kanca/makara+gerilim döngüleri/sıçrama/thrash/fanfare/coin/level_up/line_snap sayaçları, adım sınıflandırması, **sakin ortam** (wind/birds/water loop başlamaz, yağmur çok hafif, menü ×0.5), tekne motor+kürek, `pike.audio.volume sfx 0` → `AUDIO OK` (`Lvl_Lake01`, `-nosound` OK). Net mod 2 gözlemci `splash_lure`/`splash_big` sayar, UI open/close çalmaz.
- `pike.fishing.autotest 60` = savaş yok; ana menü (`Lvl_MainMenu`): `AMainMenuGameMode`, pawn yok, `MenuCamera`, kayıt yokken `Play/Multiplayer/Settings/Quit`, kayıtla `Continue`, Play→`Lvl_Lake01` ve Continue hedef haritası (OpenLevel yok, test kancası), ses kaydırıcıları (bellek içi), kamera salınımı, klavye gezinme sarma, Esc, Quit isteği → `MAINMENU OK`. Çalıştırma: `& .\Tools\run_autotests.ps1 -Modes 60 -Map /Game/Menu/Lvl_MainMenu`
- `pike.fishing.autotest 61` = savaş yok; su altı PiP: yerel `UUnderwaterViewComponent` etkin, yem suda değilken yakalama kapalı, `Off` iken RT yok, `Corner` + yaklaşma balığı → 480×270 RT / ≤30 Hz, yaklaşma aşamaları approach→inspect→strike→shake, yem suda iken kamera Z < su yüzeyi Z ve pitch ∈ [−35, −10], aktör ≤8, yem temizlenince kapanır; logda `Ensure` / `Template Mismatch` yok → `UNDERWATER OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 62` = savaş yok; atış pozu: Idle'da poz ≈ 0; `Charging` **1.0 sn** sonra FP kök pitch > +20° ve geri ofset X < −6 cm; bırakıştan 0.2 sn içinde pitch < −8° (kırbaçlama); 1.2 sn sonra |pitch| < 3° (nötr); TP aynı yönde; → `CASTPOSE OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 63` = savaş yok; **atış taraması**: 75 atış (`power` 0.05/0.25/0.5/0.75/1.0 × `yaw` −60/−30/0/+30/+60 × `pitch` −30/−10/+10). Her atış için `Water/Ground`, mesafe (m), uçuş süresi, durduran aktör/bileşen, `hung` loglanır; özet satırı `CastSweep: summary ...`; kabul: `hung=0`, tam güçte en uzak göl yönü atışı ~66–67 m, min güç ~7–11 m, `AutoTest: CASTSWEEP OK` (`Lvl_Lake01`).
- `pike.fishing.autotest 64` = savaş yok; **calm audio**: kıyıya yakın 60 sn simülasyonda ≥3 `PikeAudio: wave lap ...`, 80 m+ uzakta 60 sn'de 0 dalga, `AmbWindLoop`/`AmbBirdsLoop`/`AmbWaterLoop` aktif değil, SFX/UI tablo hacimleri 0.6'yı geçmiyor → `CALMAUDIO OK` (`Lvl_Lake01`).
- `pike.fishing.autotest 65` = savaş yok; **reel crank/spool**: `SM_Rod_ReelCrank` yüklenir, `SM_Rod_Handle` üzerinde `Reel` soketine bağlıdır; atış uçuşunda spin hızı > 0, mücadelede toplarken crank açısı ≥ 90° değişir, boştayken ≥ 0.5 sn drift ≤ 3° → `REELCRANK OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 66` = savaş yok; **yürüyüş hissi**: 0.1 sn'de hız < %60 MaxWalkSpeed (ivme), 1.2 sn'de ≈ MaxWalkSpeed; bırakınca 0.1 sn hız > 0, 0.8 sn içinde < 5 cm/s; yürürken bob ofseti ≠ 0, durduktan 0.5 sn sonra < 0.1 cm; zıpla→inişte kamera Z ofseti negatif → `WALKFEEL OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 67` = savaş yok; **balık davranışı**: Approach→Inspect→Strike→Shake sırası (<12 sn), Leave ≤2.5 sn'de yok olur, fight-hold 6 sn yemden ≤150 cm + dart varyansı >30 cm, `AFishJumpActor::GetDuration()` ≈ `2*sqrt(2*Peak/980)` (±0.05) → `FISHBEHAVIOR OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 68` = savaş yok; grafik ayarları round-trip + Settings widget → `GRAPHICS OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 69` = savaş yok; **lokalizasyon**: en→tr NSLOCTEXT (≥10 anahtar), PO kapsama ≥%95, `GameUserSettings` Culture yazımı; bitince Culture=`en` → `LOCALIZATION OK` (`Lvl_Lake01`). Elle: `pike.lang tr` / `pike.lang en`
- `pike.fishing.autotest 70` = savaş yok; yem su etkileşimi (plop / wake / ripple) → `LUREWATER OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 71` = savaş yok; kıyı/sığ ısırma mantığı → `SHOREBITE OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 72` = savaş yok; tekne satın alınca otomatik kuşan + iskele board/drive/leave UX → `BOATUX OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 73` = savaş yok; misina dünya/iskele clip yok → `LINECLIP OK` (`Lvl_Lake01`)
- `pike.fishing.autotest 74` = savaş yok; **kaya tırmanma / engel teşhisi**: en yakın kara kaya HISMC; `minGap` (kapsül kenarı ↔ kaya bounds), `onTop`, BLOCKER sweep (`AutoTest ROCKCLIMB BLOCKER: ...`); geçme: `minGap≤20` ve (`onTop` veya hedefe ≤60 cm + diğer taraf). Kırmızı kalabilir (içerik düzeltmesi sonra) → üç harita
- `pike.fishing.autotest 75` = savaş yok; **oyuncu botu (PLAYBOT)**: tohum 1234, ~4 dk oyun zamanı, gerçek girdi API'leri + her kare invariant; bitiş `PLAYBOT OK (0 violations)` veya `PLAYBOT FAIL n violations` + kural özeti/örnekler → üç harita (`Lvl_Lake01/02/03`)
- Süre: mod 1–2, 8–17, 20–28, 30, 32–50, 53, 55, 57, 58, 60, 61, 62, 66 için ~90 sn, mod **63 ~150 sn**, mod **64 ~150 sn**, mod 59 ~180 sn, mod 54 ~180 sn, mod 51 ~420 sn, mod 52 ~180 sn, mod **74 ~60 sn**, mod **75 ~300 sn**, mod 29/31 ~180 sn, mücadele modları (3–7, 18–19) için ~120 sn, sonra süreci kapat (`Stop-Process`)
- Günlük: `PikeHunter\Saved\Logs\PikeHunter.log` → `Select-String "LogPikeFishing|LogPikeProfile|LogPikeSave|LogPikeInventory|LogPikeWeather|LogPikeQuest|LogPikeLeaderboard|LogPikeTournament|LogPikeEvent"`
- Mücadele / boy tohumu: autotest modlarında sabit **1234**; tür seçimi tohumu **4321** (tekrarlanabilir; mod 30/38/39/44 örneklemde tohum artar); hava seçimi / bite-off kendi `FRandomStream` (ana mücadele RNG akışı değişmez)
- Harita seçimi: `Tools\run_autotests.ps1 -Modes 38 -Map /Game/Lake/Lvl_Lake02` (mod 39/44 için `Lvl_Lake03`; mod 60 için `/Game/Menu/Lvl_MainMenu`)
- Kayıt slotu: autotest açıkken yalnızca `AutoTest_Profile` (gerçek `Profile.sav` dokunulmaz). Mod **10, 12, 15, 21, 23, 33, 35, 41 ve 50 hariç** her autotest başlangıçta `AutoTest_Profile` slotunu siler.
- Mod 2–17 turna zorlar (**yeni baseline**: mod 3 `Landed 59.4 sn`, `Sold +21 coins +67 xp`; sebep = daha uzun atış / daha uzun ilk mesafe, ekonomi ve balık mantığı değişmedi). Aktivite autotest'te kapalı (mod 26–27 hariç). Bite-off autotest'te kapalı (mod 31 hariç). Görevler autotest'te kapalı (mod 34–35 hariç). Açık su bölgeleri autotest'te kapalı (mod 44 hariç). Haftalık etkinlik/sezon autotest'te kapalı (mod 49–50 hariç; öne çıkan satış bonusu yalnız test bayrağıyla). Süre/rate yakalama doğrulaması autotest ve `pike.net.autotest` sırasında kapalı (mod 46 canlı `bEnforce` hariç); tür/boy/ağırlık kuralları her zaman açık. Modern mücadele (`bModern`) yalnız canlı oyun + mod 51; diğer autotest/net modları legacy fizik.
- Regresyon: kalıcılık çiftleri + 3/8–55 + net 1–5, 7–8 + mod 51 + mod 52 üç haritada (`Tools\run_autotests.ps1 -Modes 52 -Map /Game/Lake/Lvl_Lake0N`) + mod 53/54/55/56/57/58/59/60/61/62/65/66.

## Sahne ekran görüntüleri (`pike.shots 1` / `2`)

Gerçek render ister (`-nullrhi` değil). Editör kapalı:

```powershell
powershell -File Tools\capture_stage_shots.ps1
# veya:
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -windowed -ResX=1280 -ResY=720 -RenderOffScreen -nosplash -nosound -unattended -log -ExecCmds="pike.shots 1"

# Ana menü sahneleri (m01…m10):
powershell -File Tools\capture_stage_shots.ps1 -Map /Game/Menu/Lvl_MainMenu -Cmd "pike.shots 2"
```

Beklenen (`pike.shots 1`): `PikeHunter\Saved\StageShots\` altında `s01_idle` … `s08_escaped` + `s09_menu_p1`…`p9` + `s10_hud_idle_close` + `s11_tension_low` + `s12_tension_high_warning` + `s13_hud_prompt_idle` + `s14_cast_power` + `s15_hud_coin_gain` + `s16_fight_hud_full` + `s17_fight_warning` + `s18_ui_scale_720` + `s19_ui_scale_1440` + `s20_catch_card` + `s21_catch_card_trophy_full` + `s22_level_up` + `s23_reward_toast` + `s24_quest_toast` + `s25_shop_locked_card` + `s26_shop_not_enough_coins` + `s27_inventory_equipped` + `s28_menu_1280x720` + `s29_menu_2560x1440` + `s30_hands_idle` + `s31_hands_fight` + `s32_look_down` + `s33_hands_720p` + `s34_pause_card` + `s35_underwater_approach` + `s36_underwater_bite` + `s37_underwater_fight` + `s38_underwater_close` + `s39_cast_backswing` + `s40_cast_whip` PNG (**48 dosya**); menü sayfaları gerçek içerikle çekilir (p1 Inventory: seçili Trail Rod; p2 Shop: Lv1 + 10 coin, kilitli kart; p3 Map: "You are here"; p5 Journal: 1–2 keşfedilmiş tür; p6 Trophies: 2–3 tohumlanmış trofe; p7 Boards: sıralama isteği; p9 Online: host/find satırları), sahne bittikten sonra profil/envanter bellekte eski haline döner (diske yazılmaz); s28/s29/s33 `FPikeUITheme::SetForcedViewportHeight(720/1440)` ile ölçeği zorlar; s30–s33 eldivenli eller + olta (s32 pitch −60°, Manny kolu yok); s34 Esc duraklatma kartı (`Resume` / `Main menu` / `Quit`); s35–s38 su altı PiP (Water eklentisi uyumlu: kamera yüzey altında, teal post-process; yaklaşma/yutma/mücadele + ağız-yem yakın plan); s39 şarjda olta geride (backswing); s40 bırakışta olta ileride + yem olta ucunda; arayüz (Slate/UMG) dahil; `report.txt` (hazır olma + dosya boyutu + sahne farkı % + `ui=` taşma/minFont kontrolü; yem için `lureZ-waterZ` / `inLake` / `los`, misina için `segs` / `tipScr` / `linePx`); logda `ShotTool: DONE` ve `Ensure`/`Template Mismatch` yok (uyarı/`WARNING` yoksa temiz). Yem sahne mesafesi ≈750 cm (göl içinde). Menü açıkken FP olta/eller gizlenir. Misina ISM dönüşümleri **world-space** (`BatchUpdateInstancesTransforms` bWorldSpace=true). Nordic dusk UI kiti: `FPikeUITheme` (DPI `clamp(H/1080,0.7,1.8)`), `SPikePanel`/`SPikeChip`/`SPikeKeyCap`/`SPikeBar`/`SPikeIcon`/`SPikeToast`/`SPikeCatchDecisionRow`.

Beklenen (`pike.shots 2`, harita `/Game/Menu/Lvl_MainMenu`): `m01_main` (kayıt yok / Play), `m02_main_continue` (Lv4 · Green Lake + profil chip), `m03_settings`, `m04_multiplayer`, `m05_host_form` (kilitli göl kartı), `m06_room_list` (Full / Version mismatch / normal), `m07_lobby_host` (Start pasif), `m08_lobby_ready` (Start aktif), `m09_lobby_client` (Ready), `m10_main_wide` (1600×900); `report.txt` + `ShotTool: DONE`. Not: mod 2 `AMainMenuPlayerController` üzerinden çalışır (`FishingComponent` menü haritasında yok).
- Kayıt sürümü: **8** (haftalık etkinlik/sezon; v1–v7 yüklemede `SeasonIndex`/`WeekIndex` = şimdi, puan/ilerleme 0). Zaman/hava/aktivite kayda yazılmaz. `SpeciesRecords` kayda yazılmaz (TMap'lerden yüklemede yeniden üretilir).
- Ekipman: 6 kategori (Rod/Reel/Line/Lure/Leader/Boat). Mod 11: Rod/Reel/Line/Leader=3, Lure=6, Boat=4. Tab sayfaları: Inventory → Shop → Map → Quests → Journal → Trophies → Online → Boards → Events.
- Debug CVar (shipping dışı): `pike.time.daylength_min` (varsayılan 24), `pike.time.set_hour`, `pike.time.set_weather`, `pike.quest.day` (>0 ise görev gün numarası), `pike.event.utc_override` (>0 ise etkinlik UTC saati)

## Kalıcılık çiftleri art arda koşulmalı

Kalıcılık çiftleri **art arda** koşulmalı (22→23, 34→35, …). Araya başka mod girerse `AutoTest_Profile` slotu silinir ve ikinci mod yanlış hata verir.

Çiftler (her biri ayrı süreç, birinci sonra hemen ikinci):

| Birinci (yazar) | İkinci (okur) | Beklenen |
| --- | --- | --- |
| 9 | 10 | `SAVELOAD OK` → `PERSIST OK` |
| 11 | 12 | `INVENTORY OK` → `INVENTORY PERSIST OK` |
| 14 | 15 | `SHOP OK` → `SHOP PERSIST OK` |
| 20 | 21 | `SPECIES OK` → `SPECIES PERSIST OK` |
| 22 | 23 | `LAKE OK` → `LAKE PERSIST OK` |
| 32 | 33 | `LEADER OK` → `LEADER PERSIST OK` |
| 34 | 35 | `QUEST OK` → `QUEST PERSIST OK` |
| 40 | 41 | `BOAT OK` → `BOAT PERSIST OK` |
| 49 | 50 | `EVENTS OK` → `EVENTS PERSIST OK` |

Not: Autotest açıkken BeginPlay `LastLakeId`'yi mevcut haritadan senkronlamaz; mod 37 `SyncLastLakeIdFromWorld()`'ü kendisi çağırır.

## Kayıt kalıcılığı (mod 9 → sonra ayrı süreçte mod 10)

Sırayla **iki ayrı süreç** çalıştır (editör kapalı):

```powershell
# 1) Kaydet + aynı süreçte geri yükle
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 9"
# DONE görünce Stop-Process; logda SAVELOAD OK olmalı

# 2) Yeni süreç: diskteki AutoTest_Profile ile kalıcılık
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 10"
# DONE görünce Stop-Process; logda PERSIST OK olmalı
```

Beklenen sabitler (formülden; `PricePerKg=10`, `BaseXp=25`, `XpPerCm=0.6`, `XpBase=70`): StartingMoney 50 + Rare sat 118/142 + Legendary sat 528/282 + Common trofe XP 69 → money=696, xp=493, level=3, trophies=1.

## Envanter kalıcılığı (mod 11 → sonra ayrı süreçte mod 12)

Sırayla **iki ayrı süreç** çalıştır (editör kapalı):

```powershell
# 1) Katalog / grant / equip / migration + kaydet
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 11"
# DONE görünce Stop-Process; logda INVENTORY OK ve MIGRATION OK olmalı

# 2) Yeni süreç: diskteki AutoTest_Profile ile envanter kalıcılığı
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 12"
# DONE görünce Stop-Process; logda INVENTORY PERSIST OK olmalı
```

Beklenen kuşanma: rod_trail, reel_smooth, line_mono (starter), lure_spoon (starter).

## Mağaza kalıcılığı (mod 14 → sonra ayrı süreçte mod 15)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 14"
# DONE → SHOP OK

& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 15"
# DONE → SHOP PERSIST OK
```

## Beklenen günlük satırları (`autotest 2`)

```
AutoTest: starting charge
AutoTest: releasing cast
Cast: power 1.00, speed 2200 cm/s (rod x1.00)
Lure ... entered water ...
Bite scheduled in X.X s (lure x1.00)
Bite: fish is biting, window 1.5 s (species pike)
AutoTest: bite seen, hooking in 0.3 s
AutoTest: setting hook
Hook set: reaction time 0.30 s
Tackle: drag 12.0 kg, reel 6.0 kg @ 180 cm/s, line 10 kg / 5500 cm
Fight started: distance NNNN cm, size alpha X.XX
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 1`)

```
AutoTest: starting charge
AutoTest: releasing cast
Cast: power 1.00, speed 2200 cm/s (rod x1.00)
Lure ... entered water ...
Bite scheduled in X.X s (lure x1.00)
Bite: fish is biting, window 1.5 s (species ...)
Fish escaped: no reaction within 1.5 s
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 3`)

```
... Hook set ...
Fight started: distance NNNN cm, size alpha X.XX
AutoTest: tension ... stamina ...   (seyrek, ~1 sn)
Fight result: Landed (stamina X.XX, time NN.N s)
Catch: Northern Pike NN cm N.NN kg Common|Uncommon|Rare|Legendary (fight NN.N s)
AutoTest: catch screen, deciding in 0.5 s
AutoTest: selling fish
Decision: Sold (+X coins, +Y xp)
Profile: sold ... +X coins +Y xp -> money=... xp=... level=...
Save: slot 'AutoTest_Profile' money=... xp=... trophies=... -> ok
AutoTest: DONE
```

Mücadele süresi tercihen **20–60 sn** aralığında olmalı.

## Beklenen günlük satırları (`autotest 6`)

```
... Hook set ...
Fight started: distance NNNN cm, size alpha X.XX
Fight result: Landed (...)
Catch: Northern Pike ...
AutoTest: catch screen, deciding in 0.5 s
AutoTest: releasing fish
Decision: Released (+Y xp)
Profile: released ... +Y xp -> xp=... level=...
Save: slot 'AutoTest_Profile' ... -> ok
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 7`)

```
... Hook set ...
Fight started: distance NNNN cm, size alpha X.XX
Fight result: Landed (...)
Catch: Northern Pike ...
AutoTest: catch screen, deciding in 0.5 s
AutoTest: trophying fish
Decision: Trophy (+Y xp, 1/10)
Profile: trophy ... +Y xp (1/10) -> xp=... level=...
Save: slot 'AutoTest_Profile' ... -> ok
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 8`)

```
AutoTest: running economy checks
AutoTest: economy Common 50 cm 0.73 kg -> price=7 xp=55
AutoTest: economy Rare 90 cm 4.2 kg -> price=118 xp=142
AutoTest: economy Legendary 115 cm 8.8 kg -> price=528 xp=282
Profile: sold ... (üç satış; en az bir LEVEL UP satırı)
Profile: LEVEL UP -> ...
Profile: trophy ... (kapasite dolana kadar)
Decision: Trophy room full (lighter than all trophies)
AutoTest: ECONOMY OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 9`)

```
AutoTest: running save/load checks
Save: slot 'AutoTest_Profile' ... -> ok   (sat / trofe sonrası)
AutoTest: saved money=696 xp=493 level=3 trophies=1
Save: loaded slot 'AutoTest_Profile' money=696 xp=493 level=3 trophies=1
AutoTest: SAVELOAD OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 10`)

```
Save: loaded slot 'AutoTest_Profile' money=696 xp=493 level=3 trophies=1
AutoTest: running persist checks
AutoTest: PERSIST OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 11`)

```
AutoTest: running inventory checks
Inventory: granted rod_trail
Inventory: equipped rod_trail (Rod)
Inventory: granted reel_smooth
Inventory: equipped reel_smooth (Reel)
AutoTest: INVENTORY OK
AutoTest: MIGRATION OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 12`)

```
Save: loaded slot 'AutoTest_Profile' ...
AutoTest: running inventory persist checks
AutoTest: INVENTORY PERSIST OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 13`)

```
AutoTest: running pacing checks
AutoTest: pacing median coins=12.0 median xp=60.0 (mean coins=58.4 mean xp=79.3)
AutoTest: pacing catches to afford 150 coins=8.3
AutoTest: pacing catches to reach level 3=4.2
AutoTest: pacing catches to reach level 6=28.9
AutoTest: pacing catches to afford 450 coins=33.3
AutoTest: PACING OK
AutoTest: DONE
```

(Son denge: turna/perch/zander aynı; carp/catfish spoon'da düşük çekim → medyan değişmedi, mean biraz yükseldi. Tempo **starter spoon** + 5 tür; tohum 4321/1234.)

## Beklenen günlük satırları (`autotest 18`)

```
... Fight started ...
Fight result: Landed (... time N.N s)   # 8–35 sn
Catch: European Perch ...
Decision: Sold (...)
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 19`)

```
... Fight started ...
Fight result: Landed (... time N.N s)   # 20–50 sn
Catch: Zander ...
Decision: Sold (...)
AutoTest: DONE
```

## Tür seçimi + kalıcılık (mod 20 → sonra ayrı süreçte mod 21)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 20"
# DONE → SPECIES OK (yüzdeler: spoon / jerkbait / swimbait)

& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 21"
# DONE → SPECIES PERSIST OK
```

## Beklenen günlük satırları (`autotest 20`)

```
AutoTest: running species checks
AutoTest: species lure_spoon pike=38% perch=38% zander=18%
AutoTest: species lure_jerkbait pike=44% perch=19% zander=31%
AutoTest: species lure_swimbait pike=31% perch=5% zander=51%
AutoTest: SPECIES OK
AutoTest: DONE
```

Doğrulama: swimbait zander > spoon zander, spoon perch > swimbait perch, jerkbait pike payı en yüksek.
(3.4a: carp/catfish yapay yemlere düşük çekim → pike/perch/zander yüzdeleri eski 40/40/20 bandından biraz düştü; sıralama aynı.)

## Beklenen günlük satırları (`autotest 21`)

```
Save: loaded slot 'AutoTest_Profile' ...
AutoTest: running species persist checks
AutoTest: SPECIES PERSIST OK
AutoTest: DONE
```

## Göl kataloğu + kalıcılık (mod 22 → sonra ayrı süreçte mod 23)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 22"
# DONE → LAKE OK

& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 23"
# DONE → LAKE PERSIST OK
```

## Beklenen günlük satırları (`autotest 22`)

```
AutoTest: running lake checks
AutoTest: lake filter spoon no-lake pike=38% perch=38% zander=18%
AutoTest: lake filter spoon lake_01 pike=39% perch=39% zander=19%   # carp@0.5 ile artık birebir aynı değil
AutoTest: LAKE: UnknownLake = UnknownLake
AutoTest: LAKE: SameLake = SameLake
AutoTest: LAKE: LevelTooLow = LevelTooLow
AutoTest: LAKE: MapMissing = MapMissing
AutoTest: LAKE: Ok = Ok
AutoTest: LAKE OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 23`)

```
Save: loaded slot 'AutoTest_Profile' ...
AutoTest: running lake persist checks
AutoTest: LAKE PERSIST OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 24`)

```
AutoTest: running weather checks
AutoTest: weather transition rain -> cloudy   # örnek; PickNext öncekiyle aynı olmaz
AutoTest: subsystem defaults without actor => hours=12.0 weather=clear
AutoTest: WEATHER OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 25`)

```
AutoTest: running weather net checks
AutoTest: WEATHER NET OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 26`)

```
AutoTest: running activity checks
AutoTest: lake_01 spoon activity 06:00 clear=N.NNN 12:00 clear=N.NNN (rel diff NN.N%)
AutoTest: activity mix 00:00 zander=NN.N% perch=NN.N% | 12:00 zander=NN.N% perch=NN.N%
AutoTest: ACTIVITY OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 27`)

```
AutoTest: running activity live checks
AutoTest: activity live noon clear waitX=N.NNN rating=N | dawn cloudy waitX=N.NNN rating=N
Bite scheduled in X.X s (lure x1.00, activity xN.NN)
AutoTest: ACTIVITY LIVE OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 28`)

```
AutoTest: running species5 checks
AutoTest: SPECIES5 mix spoon carp@lake_01=2.3% boilie carp@lake_01=89.2% deadfish catfish@lake_03=47.0%
AutoTest: SPECIES5 OK
AutoTest: DONE
```

(Kontrol: spoon carp <10%, boilie carp >60%, deadfish catfish@lake_03 >40%, lake_03 perch=0; bait_worm/boilie/deadfish satın al+kuşan+kayıt.)

## Beklenen günlük satırları (`autotest 29`)

```
AutoTest: running species5 fight sim
FIGHTSIM: carp starter land=22% (avg 32.8 s) pro land=87% (avg 63.6 s)
FIGHTSIM: catfish starter land=0% (avg 0.0 s) pro land=68% (avg 85.2 s)
AutoTest: FIGHTSIM OK
AutoTest: DONE
```

(Hedef: carp starter %20–85 / pro >%60 / süre 15–70 sn; catfish starter <%15 / pro >%35 / pro süre 25–120 sn. Çekiş/stamina moda göre ayarlandı.)

## Beklenen günlük satırları (`autotest 30`)

```
AutoTest: running species5 live checks
AutoTest: SPECIES5 LIVE boilie carp=179/200 top=carp (179)
AutoTest: SPECIES5 LIVE spoon carp=5 pike=76 perch=78 / 200
AutoTest: SPECIES5 LIVE OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 14`)

```
AutoTest: running shop checks
Shop: buy rejected lure_jerkbait (reason: level too low ...)
Shop: bought lure_jerkbait for 120 coins -> money=0
Shop: buy rejected lure_jerkbait (reason: already owned)
Shop: buy rejected rod_pro (reason: level too low ...)
Shop: buy rejected reel_smooth (reason: not enough coins ...)
Inventory: equipped lure_jerkbait (Lure)
AutoTest: SHOP OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 15`)

```
Save: loaded slot 'AutoTest_Profile' ...
AutoTest: running shop persist checks
AutoTest: SHOP PERSIST OK
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 16`)

```
AutoTest: running tackle sim
AutoTest: tackle starter landed=NN% broke=NN% lost=NN% avgTime=N.N s avgSize=NN cm
AutoTest: tackle mid landed=NN% broke=NN% lost=NN% avgTime=N.N s avgSize=NN cm
AutoTest: tackle pro landed=NN% broke=NN% lost=NN% avgTime=N.N s avgSize=NN cm
AutoTest: TACKLE OK
AutoTest: DONE
```

Hedefler: starter `landed >= 30%`, pro `landed <= 97%`, landed monoton artan (eşitlikte avgTime azalan), `avgSize` starter < mid < pro.

## Beklenen günlük satırları (`autotest 17`)

```
AutoTest: tackle live mid gear equipped
AutoTest: starting charge
AutoTest: releasing cast
Cast: power 1.00, speed 2530 cm/s (rod x1.15)
...
Bite scheduled in X.X s (lure x0.85, activity x1.00)   # X.X ∈ [3.4, 10.2]; aktivite autotest'te kapalı
Bite: fish is biting, window 1.7 s
...
Tackle: drag 16.8 kg, reel 6.9 kg @ 225 cm/s, line 16 kg / 6500 cm
Fight started: ...
AutoTest: TACKLE LIVE OK
AutoTest: DONE
```

(Mid donanım `FEquipmentStats`: rod_trail cast×1.15 / window+0.2, reel_smooth drag×1.4 / reelPower×1.15 / reelSpeed×1.25, line_braid 16 kg / 6500 cm, lure_jerkbait wait×0.85.)

## Beklenen günlük satırları (`autotest 4`)

```
... Fight started ...
Fight result: FishLost (slack|line out)
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 5`)

```
... Fight started ...
Fight result: LineBroken (...)
AutoTest: DONE
```

## Görev kalıcılığı (mod 34 → sonra ayrı süreçte mod 35)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 34"
# DONE → QUEST OK

& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 35"
# DONE → QUEST PERSIST OK
```

## Tekne kalıcılığı (mod 40 → sonra ayrı süreçte mod 41)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 40"
# DONE → BOAT OK

& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 41"
# DONE → BOAT PERSIST OK
```

Beklenen (40): 6 kategori, Boat 4 öğe, `boat_none` starter; `UBoatCatalog` 3 tekne (none yok), hız sıralaması rowboat < motor < cruiser; Lv1'de rowboat `LevelTooLow`, para yetmezse `NotEnoughCoins`, yeterliyse alır; `boat_motor` kuşan → `GetEquippedBoatDef()->bMotorized`; v6 (5 slot) ve v4 (4 slot) → 6 + `boat_none`; menü Sağ ile Boat, 6 kategori döngüsel.

## Tekne simülasyonu (mod 42)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 42"
# DONE → BOATSIM OK
```

Beklenen: rowboat 6 sn gaz ≥ %85 Max; motor 3 sn ≥ %75; sürüklenme 8 sn < 40 cm/s; fren → geri (≤ 0.4 Max); tam hız / durağan dönüş ±%15; geriye dümen ters; dairesel gölde 4000 adım su dışına çıkmaz.

## Tekne canlı (mod 43)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 43"
# DONE → BOAT OK
```

Beklenen: tekne yok / dock uzak → binme reddi; dock’ta binme (`MOVE_None`, ataşlı); 8 sn gaz → Speed > 250, gölde kalır; kıyıya sürülünce su dışına çıkmaz; hızlıyken atış reddi / durunca Charging; dock dışı inme reddi; dock’ta inme; teknedeyken `TravelToLake(lake_02)` → Busy; test tekne/dock temizler (kalıcılık yok).

## Journal / Trophies (mod 36)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 36"
# DONE → JOURNAL OK
```

Beklenen: boş `SpeciesRecords` → pike+perch yakalama → 2 kayıt / rekor boy; kaydet-yükle sonrası yeniden üretim; günlük satır biçimi ve göl listeleri; trofe ağırlık sıralaması; `SellTrophy` para (`floor*0.6`, min 1) XP/`TotalCatches` değişmez; çift Enter satışı; sayfa değişince onay iptali; Q/E 6 sayfa döngüsü.

## Göl hava ağırlıkları (mod 37) + harita testleri (mod 38 / 39)

```powershell
# Her haritada geçer (ör. Lake01)
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 37"
# DONE → LAKEWEATHER OK

# Misty Lake — yanlış haritada SKIP
Tools\run_autotests.ps1 -Modes 38 -Map /Game/Lake/Lvl_Lake02
# veya:
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake02 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 38"
# DONE → LAKE02 OK (Lvl_Lake01'de: LAKE02 SKIP)

# Deep Lake
Tools\run_autotests.ps1 -Modes 39 -Map /Game/Lake/Lvl_Lake03
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake03 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 39"
# DONE → LAKE03 OK (Lvl_Lake01'de: LAKE03 SKIP)

# Açık su bölgeleri (yalnız Lvl_Lake03)
Tools\run_autotests.ps1 -Modes 44 -Map /Game/Lake/Lvl_Lake03
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake03 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 44"
# DONE → ZONE OK (Lvl_Lake01'de: ZONE SKIP)
```

Beklenen (37): lake_02'de fog en yüksek ve clear'dan büyük; lake_03'te fog en düşük / clear en yüksek; lake_01 dağılımı eski `PickNext` ile aynı; önceki hava tekrarlanmaz; `SyncLastLakeIdFromWorld` → `LastLakeId == GetCurrent`.

Beklenen (44): `deep_hole` merkezde bulunur, uzakta nullptr; `far_reef` yalnız MaxSpeed ≥ 1000; rowboat 320 ile kilitli; örtüşmede en yakın merkez; catfish payı deep_hole'de kıyıya göre ≥ 1.8×; pike payı far_reef'te ≥ 1.5×; boyut ortalaması +0.30 ile artar; kıyıdan atış bölgeyi yok sayar; tekneden deep_hole'de yem → `ActiveZoneId=deep_hole`, yem iptalinde temizlenir.

## Yakalama doğrulama (mod 46)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 46"
# DONE → VALIDATOR OK
```

Beklenen: saf birim — geçerli kayıt `Ok`; bilinmeyen tür; `lake_01` catfish → `SpeciesNotInLake` (lake_03 Ok); boy aralık dışı; ağırlık ±%30 `WeightMismatch`, +%10 Ok; `FightSeconds 2` → `FightTooShort`; önceki +3 sn `CatchTooSoon` / +7 sn Ok; dakikada 8 → `RateLimited` / 7 Ok; bilinmeyen+hızlı → `UnknownSpecies`. Canlı (`bEnforce`): `BuildLastCatch(10)` → `bVerified` + `BestLengthBySpecies` güncellenir; `BuildLastCatch(2)` → `FightTooShort`, rekor değişmez.

## Modern mücadele dengesi (mod 51)

```powershell
Tools\run_autotests.ps1 -Modes 51 -TimeoutSec 420
# DONE → BALANCE OK + MODERN LIVE OK
```

Beklenen (kısa): IdleBot %0; ReelOnlyBot alfa≤0.6 ≥%80; SmartBot alfa≤0.6 ≥%95 / alfa0.9 ≥%80 / kopma <%5; PanicBot %20–85; SmartBot orta boy ort. 20–70 sn; yan baskılı ≤ yan baskısız. Canlı: atış → ısırma → ReelPressed kanca → SmartBot → Landed → Sell.

## Yürüme / dünya çarpışması (mod 52)

```powershell
Tools\run_autotests.ps1 -Modes 52 -Map /Game/Lake/Lvl_Lake01 -TimeoutSec 180
Tools\run_autotests.ps1 -Modes 52 -Map /Game/Lake/Lvl_Lake02 -TimeoutSec 180
Tools\run_autotests.ps1 -Modes 52 -Map /Game/Lake/Lvl_Lake03 -TimeoutSec 180
# veya:
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 52"
# DONE → WALK OK
```

Beklenen: her yönde `FeetZ ≥ WaterZ − 60` ve derin suya giriş ≤ 180 cm; 12 kayada kutu içine yarıçapın %60'ından fazla girilmez; iskelede `FeetZ ≥ deckZ − 20` ve `Y ≥ dockRootY + 100`; Visibility `LakeBarrier`'a çarpmaz; yem `bInWater` + ısırma; tekne Speed > 250.

## Ses alt sistemi (mod 59)

```powershell
Tools\run_autotests.ps1 -Modes 59 -TimeoutSec 180
# veya:
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 59"
# DONE → AUDIO OK
```

Beklenen: 27 `/Game/Audio/SW_*` yolu yüklenir; menü open/close/click/error; atış `cast_whoosh` + `splash_lure` (±50 cm); `bite_plop`/`hook_set`; `reel_loop` basılıyken açık, bırakınca ≤0.5 sn kapanır; gerilim 0.9 → `line_creak` vol>0.3, 0.3'te kapanır; jump `splash_big` ≥2; land `catch_fanfare` + `fish_thrash`; sell `coin`; XP `level_up`; kopma `line_snap`+`ui_error`; ~10 m yürüyüş 5–7 adım; kuş gündüz>0.2×bus / saat 23 → <0.02; rain → rain vol; menü ortam ×0.5; motor vol hızla artar; kürek `oar_splash` artar; `sfx 0` → SFX lastVol 0. Konsol: `pike.audio.volume`, `pike.audio.dump`.

Not: `-ExecCmds="pike.fishing.autotest N"` bu projede dünya yüklenmeden önce CVar'ı set ediyor; ekstra `-ini` gerekmedi.
Hata ayıklama: `pike.save.reset` gerçek `Profile` slotunu siler ve oyun sürerken profili başlangıç değerlerine döndürür (shipping dışı).
Debug: `pike.quest.day N` görev gün numarasını sabitler (shipping dışı).
