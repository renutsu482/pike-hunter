param([int[]]$Modes, [int]$TimeoutSec = 150, [string]$Map = "/Game/Lake/Lvl_Lake01")
$exe = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"   # console build + hidden window: nothing appears on screen
$proj = "D:\pike-hunter\PikeHunter\PikeHunter.uproject"
$log = "D:\pike-hunter\PikeHunter\Saved\Logs\PikeHunter.log"
foreach ($m in $Modes) {
    Get-Process UnrealEditor* -ErrorAction SilentlyContinue | Stop-Process -Force
    $p = Start-Process $exe -ArgumentList @($proj, $Map, "-game", "-nullrhi", "-nosplash", "-nosound", "-unattended", "-log", "-ExecCmds=`"pike.fishing.autotest $m`"") -PassThru -WindowStyle Hidden
    $start = Get-Date
    $done = $false
    while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
        Start-Sleep 3
        if (Test-Path $log) {
            if (Select-String -Path $log -Pattern "AutoTest: DONE" -Quiet) { $done = $true; break }
        }
    }
    Start-Sleep 2
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    Write-Output ("=== MODE {0} done={1} ({2:N0}s)" -f $m, $done, ((Get-Date) - $start).TotalSeconds)
    Select-String -Path $log -Pattern "LAKE|SPECIES|AutoTest: DONE|Sold|Landed|OK|FAIL|Error:" | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' } | Select-Object -Last 14
    Copy-Item $log ("D:\pike-hunter\PikeHunter\Saved\Logs\mode{0}.copy.log" -f $m) -Force
}
