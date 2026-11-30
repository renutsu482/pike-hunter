# Takes an in-game screenshot (real renderer, first-person view at the PlayerStart) of a lake level so Claude can see the rod / hands.
# Usage:  powershell -File Tools\capture_game_shot.ps1 -Lake lake_01 [-Cmds "pike.time.set_hour 17"] [-Delay 6]
# Editor must be CLOSED. Opens the game window (windowed 1280x720) for ~40-60 s, then closes it. Result: PikeHunter\Saved\GameShots\<lake>_<n>.png
param(
    [string]$Lake = "lake_01",
    [string]$Cmds = "",
    [int]$Shots = 1
)
$repo = Split-Path -Parent $PSScriptRoot
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { Write-Error "Unreal Editor is running. Close it first."; exit 2 }
$editor = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
$project = Join-Path $repo "PikeHunter\PikeHunter.uproject"
$maps = @{ "lake_01" = "/Game/Lake/Lvl_Lake01"; "lake_02" = "/Game/Lake/Lvl_Lake02"; "lake_03" = "/Game/Lake/Lvl_Lake03" }
$shotRoot = Join-Path $repo "PikeHunter\Saved\Screenshots"
$start = Get-Date
$exec = "HighResShot 1280x720"
if ($Cmds) { $exec = "$Cmds,$exec" }
$p = Start-Process -FilePath $editor -ArgumentList "`"$project`"", $maps[$Lake], "-game", "-windowed", "-ResX=1280", "-ResY=720", "-nosound", "-unattended", "-nosplash", "-RenderOffScreen", "-log", "-ExecCmds=`"$exec`"" -PassThru -WindowStyle Hidden
$deadline = (Get-Date).AddSeconds(150)
$found = @()
while ((Get-Date) -lt $deadline) {
    Start-Sleep 4
    $found = @(Get-ChildItem $shotRoot -Recurse -Filter "HighresScreenshot*.png" -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $start })
    if ($found.Count -ge $Shots) { break }
    if ($p.HasExited) { break }
}
Start-Sleep 2
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
$out = Join-Path $repo "PikeHunter\Saved\GameShots"
New-Item -ItemType Directory -Force -Path $out | Out-Null
$i = 0
foreach ($f in ($found | Sort-Object LastWriteTime)) {
    $i++
    $dest = Join-Path $out ("{0}_{1}.png" -f $Lake, $i)
    Copy-Item $f.FullName $dest -Force
    $dest
}
if ($found.Count -eq 0) { "NO screenshot produced" }
