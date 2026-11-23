# Başsız (headless) balık tutma testi

Unreal Editor kapalıyken çalıştır. Harita: `Lvl_Lake01` (oyuncu güney kıyıda, +Y'ye bakar; tam güçte yem suya düşer).

## Komut (PowerShell)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 2"
```

Modlar:
- `pike.fishing.autotest 1` = otomatik atış, ısırınca tepki yok → balık kaçar, `DONE`
- `pike.fishing.autotest 2` = otomatik atış + iğne takma → `Fight started`, `DONE` (mücadeleye girince biter)
- `pike.fishing.autotest 3` = iyi oyuncu botu (makara + drag ~0.7) → `Landed` → yakalama ekranı → otomatik **Keep**, sonra `DONE`
- `pike.fishing.autotest 4` = pasif (makara yok, drag 0.4) → beklenen `Fight result: FishLost`, sonra `DONE`
- `pike.fishing.autotest 5` = sert (makara sürekli, drag 1.0) → beklenen `Fight result: LineBroken`, sonra `DONE`
- `pike.fishing.autotest 6` = iyi oyuncu botu (mod 3 ile aynı) → `Landed` → yakalama ekranı → otomatik **Release**, sonra `DONE`
- Süre: mod 1–2 için ~90 sn, mücadele modları (3–6) için ~120 sn, sonra süreci kapat (`Stop-Process`)
- Günlük: `PikeHunter\Saved\Logs\PikeHunter.log` → `Select-String LogPikeFishing`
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
AutoTest: keeping fish
Decision: Kept (total 1, best NN cm)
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
Decision: Released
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
