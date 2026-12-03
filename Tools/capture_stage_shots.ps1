# Runs the in-game staged screenshot tool (pike.shots 1): the game stages idle / cast / bite / fight / jump / landed / menu scenes and saves PNGs.
# Usage:  powershell -File Tools\capture_stage_shots.ps1 [-Lake lake_01] [-Cmd "pike.shots 1"]
# Hidden window (-RenderOffScreen). Editor must be CLOSED. Result: PikeHunter\Saved\StageShots\*.png (copied to Saved\StageShots_last when done).
param(
    [string]$Lake = "lake_01",
    [string]$Cmd = "pike.shots 1",
    [int]$TimeoutSec = 240,
    [string]$Map = ""        # optional full map path, e.g. /Game/Menu/Lvl_MainMenu (overrides -Lake)
)
$repo = Split-Path -Parent $PSScriptRoot
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { Write-Error "Unreal Editor is running. Close it first."; exit 2 }
$editor = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
$project = Join-Path $repo "PikeHunter\PikeHunter.uproject"
$maps = @{ "lake_01" = "/Game/Lake/Lvl_Lake01"; "lake_02" = "/Game/Lake/Lvl_Lake02"; "lake_03" = "/Game/Lake/Lvl_Lake03" }
$outDir = Join-Path $repo "PikeHunter\Saved\StageShots"
$log = Join-Path $repo "PikeHunter\Saved\Logs\stage_shots.log"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
Get-ChildItem $outDir -Filter *.png -ErrorAction SilentlyContinue | Remove-Item -Force
Remove-Item $log -Force -ErrorAction SilentlyContinue
$mapPath = if ($Map) { $Map } else { $maps[$Lake] }
$p = Start-Process -FilePath $editor -ArgumentList "`"$project`"", $mapPath, "-game", "-windowed", "-ResX=1280", "-ResY=720", "-RenderOffScreen", "-nosplash", "-nosound", "-unattended", "-log", "-abslog=`"$log`"", "-ExecCmds=`"$Cmd`"" -PassThru -WindowStyle Hidden
$start = Get-Date
$done = $false
while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep 4
    if ((Test-Path $log) -and (Select-String -Path $log -Pattern "ShotTool: DONE" -Quiet)) { $done = $true; break }
    if ($p.HasExited) { break }
}
Start-Sleep 2
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
Write-Output ("done={0} ({1:N0}s)" -f $done, ((Get-Date) - $start).TotalSeconds)
Get-ChildItem $outDir -Filter *.png | Sort-Object Name | ForEach-Object { $_.FullName }
if (Test-Path $log) { Select-String -Path $log -Pattern "ShotTool:" | Select-Object -Last 15 | ForEach-Object { $_.Line } }
