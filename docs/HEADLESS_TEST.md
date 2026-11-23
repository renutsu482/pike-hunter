# Başsız (headless) balık tutma testi

Unreal Editor kapalıyken çalıştır. Harita: `Lvl_Lake01` (oyuncu güney kıyıda, +Y'ye bakar; tam güçte yem suya düşer).

## Komut (PowerShell)

```powershell
& "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "D:\pike-hunter\PikeHunter\PikeHunter.uproject" /Game/Lake/Lvl_Lake01 -game -nullrhi -nosound -unattended -log -ExecCmds="pike.fishing.autotest 2"
```

- `pike.fishing.autotest 1` = otomatik atış, ısırınca tepki yok → balık kaçar, `DONE`
- `pike.fishing.autotest 2` = otomatik atış + ısırınca otomatik iğne takma → `Hooked`, `DONE`
- Süre: en fazla ~90 sn, sonra süreci kapat (`Stop-Process`)
- Günlük: `PikeHunter\Saved\Logs\PikeHunter.log` → `Select-String LogPikeFishing`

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

Not: `-ExecCmds="pike.fishing.autotest N"` bu projede dünya yüklenmeden önce CVar'ı set ediyor; ekstra `-ini` gerekmedi.
