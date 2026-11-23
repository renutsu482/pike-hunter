# Başsız (headless) balık tutma testi

Unreal Editor kapalıyken çalıştır. Harita: `Lvl_Lake01` (oyuncu güney kıyıda, +Y'ye bakar; tam güçte yem suya düşer).

## Komut (PowerShell)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 2"
```

Modlar:
- `pike.fishing.autotest 1` = otomatik atış, ısırınca tepki yok → balık kaçar, `DONE`
- `pike.fishing.autotest 2` = otomatik atış + iğne takma → `Fight started`, `DONE` (mücadeleye girince biter)
- `pike.fishing.autotest 3` = iyi oyuncu botu (makara + drag ~0.7) → `Landed` → yakalama ekranı → otomatik **Sell**, sonra `DONE`
- `pike.fishing.autotest 4` = pasif (makara yok, drag 0.4) → beklenen `Fight result: FishLost`, sonra `DONE`
- `pike.fishing.autotest 5` = sert (makara sürekli, drag 1.0) → beklenen `Fight result: LineBroken`, sonra `DONE`
- `pike.fishing.autotest 6` = iyi oyuncu botu (mod 3 ile aynı) → `Landed` → yakalama ekranı → otomatik **Release**, sonra `DONE`
- `pike.fishing.autotest 7` = iyi oyuncu botu (mod 3 ile aynı) → `Landed` → yakalama ekranı → otomatik **Trophy**, sonra `DONE`
- `pike.fishing.autotest 8` = savaş yok; sabit sahte balıklarla fiyat/XP, satışla seviye, trofe kapasitesi → `ECONOMY OK`, sonra `DONE`
- Süre: mod 1–2 ve 8 için ~90 sn, mücadele modları (3–7) için ~120 sn, sonra süreci kapat (`Stop-Process`)
- Günlük: `PikeHunter\Saved\Logs\PikeHunter.log` → `Select-String "LogPikeFishing|LogPikeProfile"`
- Mücadele / boy tohumu: autotest modlarında sabit **1234** (tekrarlanabilir)

## Beklenen günlük satırları (`autotest 2`)

```
AutoTest: starting charge
AutoTest: releasing cast
Cast: power 1.00, speed 2200 cm/s
Lure ... entered water ...
Bite scheduled in X.X s
Bite: fish is biting, window 1.5 s
AutoTest: bite seen, hooking in 0.3 s
AutoTest: setting hook
Hook set: reaction time 0.30 s
Fight started: distance NNNN cm, size alpha X.XX
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 1`)

```
AutoTest: starting charge
AutoTest: releasing cast
Cast: power 1.00, ...
Lure ... entered water ...
Bite scheduled in X.X s
Bite: fish is biting, window 1.5 s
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
AutoTest: DONE
```

## Beklenen günlük satırları (`autotest 8`)

```
AutoTest: running economy checks
AutoTest: economy Common 50 cm 0.73 kg -> price=6 xp=35
AutoTest: economy Rare 90 cm 4.2 kg -> price=94 xp=92
AutoTest: economy Legendary 115 cm 8.8 kg -> price=422 xp=183
Profile: sold ... (üç satış; en az bir LEVEL UP satırı)
Profile: LEVEL UP -> 2
Profile: trophy ... (kapasite dolana kadar)
Decision: Trophy room full (smaller than all trophies)
AutoTest: ECONOMY OK
AutoTest: DONE
```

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

Not: `-ExecCmds="pike.fishing.autotest N"` bu projede dünya yüklenmeden önce CVar'ı set ediyor; ekstra `-ini` gerekmedi.
