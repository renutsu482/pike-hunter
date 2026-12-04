# Measures real frame times of a lake level with the GPU (game mode, 1920x1080 windowed) using the CSV profiler.
# Usage:  powershell -File Tools\measure_fps.ps1 -Lake lake_01 [-Frames 900] [-ScreenPercentage 100]
# Editor must be CLOSED. The game window opens for ~30-60 s, then the script closes it and prints avg / p95 / worst frame time.
# The player stands still at the PlayerStart; the time-of-day / weather actor runs, so lights and fog are live.
param(
    [string]$Lake = "lake_01",
    [int]$Frames = 900,
    [string]$Cmd = ""
)
$repo = Split-Path -Parent $PSScriptRoot
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { Write-Error "Unreal Editor is running. Close it first."; exit 2 }
$editor = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
$project = Join-Path $repo "PikeHunter\PikeHunter.uproject"
$maps = @{ "lake_01" = "/Game/Lake/Lvl_Lake01"; "lake_02" = "/Game/Lake/Lvl_Lake02"; "lake_03" = "/Game/Lake/Lvl_Lake03" }
$csvDir = Join-Path $repo "PikeHunter\Saved\Profiling\CSV"
$before = @{}
if (Test-Path $csvDir) { Get-ChildItem $csvDir -Filter *.csv | ForEach-Object { $before[$_.FullName] = $true } }

$exec = "t.MaxFPS 0,csvprofile frames=$Frames"
if ($Cmd) { $exec = "$Cmd,$exec" }
$p = Start-Process -FilePath $editor -ArgumentList "`"$project`"", $maps[$Lake], "-game", "-windowed", "-ResX=1920", "-ResY=1080", "-nosound", "-unattended", "-nosplash", "-RenderOffScreen", "-log", "-ExecCmds=`"$exec`"" -PassThru -WindowStyle Hidden
$deadline = (Get-Date).AddSeconds(240)
$csv = $null
while ((Get-Date) -lt $deadline) {
    Start-Sleep 5
    if (Test-Path $csvDir) {
        $new = Get-ChildItem $csvDir -Filter *.csv | Where-Object { -not $before.ContainsKey($_.FullName) } | Sort-Object LastWriteTime | Select-Object -Last 1
        if ($new -and ((Get-Date) - $new.LastWriteTime).TotalSeconds -gt 15) { $csv = $new; break }
    }
    if ($p.HasExited) { break }
}
Start-Sleep 2
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }; Start-Sleep 3
if (-not $csv) { Write-Output "NO CSV produced (the csvprofile command may need a different console variable)"; exit 1 }

# CSV columns: frame time columns are "FrameTime" (ms), "GameThreadTime", "RenderThreadTime", "GPUTime"
$rows = Import-Csv $csv.FullName
$cols = $rows[0].PSObject.Properties.Name
function Stat($name) {
    if ($cols -notcontains $name) { return $null }
    $num = 0.0
    $v = $rows | ForEach-Object { if ([double]::TryParse($_.$name, [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$num)) { $num } } | Where-Object { $_ -gt 0 } | Select-Object -Skip 60   # skip warm-up frames and metadata rows
    if (-not $v) { return $null }
    $s = $v | Sort-Object
    [pscustomobject]@{ Column = $name; AvgMs = [math]::Round(($v | Measure-Object -Average).Average, 2); P95Ms = [math]::Round($s[[int]($s.Count * 0.95)], 2); WorstMs = [math]::Round($s[-1], 2); AvgFps = [math]::Round(1000.0 / ($v | Measure-Object -Average).Average, 1) }
}
"{0}  ({1} frames)  csv: {2}" -f $Lake, $rows.Count, $csv.Name
$result = @()
foreach ($c in "FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime") { $result += Stat $c }
$result | Format-Table -AutoSize
