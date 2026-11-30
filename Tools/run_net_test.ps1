# Runs a 2-process network test: one listen server (host) and one client, both headless (-nullrhi), and reports the NetTest lines.
# Usage:  & .\Tools\run_net_test.ps1 -Mode 1 [-Map /Game/Lake/Lvl_Lake01] [-TimeoutSec 180] [-Clients 1] [-Sessions]
# -Sessions: the host starts WITHOUT ?listen and the clients WITHOUT an IP; the test code itself hosts / finds / joins a LAN session (mode 4+).
# Both processes run `pike.net.autotest <Mode>`. Each prints "NetTest: ... OK|FAIL" lines and finally "NetTest: DONE".
# Logs: PikeHunter\Saved\Logs\net_host.log, net_client1.log, ... (separate files via -abslog). Editor must be closed.
param(
    [int]$Mode = 1,
    [string]$Map = "/Game/Lake/Lvl_Lake01",
    [int]$TimeoutSec = 180,
    [int]$Clients = 1,
    [int]$Port = 7777,
    [switch]$Sessions
)
$exe = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"   # console build + hidden window: nothing appears on screen
$proj = "D:\pike-hunter\PikeHunter\PikeHunter.uproject"
$logDir = "D:\pike-hunter\PikeHunter\Saved\Logs"
Get-Process UnrealEditor* -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep 2
$hostLog = Join-Path $logDir "net_host.log"
Remove-Item (Join-Path $logDir "net_*.log") -Force -ErrorAction SilentlyContinue
$common = @("-game", "-nullrhi", "-nosplash", "-nosound", "-unattended", "-log", "-NoVerifyGC")
$mapArg = if ($Sessions) { $Map } else { "$Map`?listen" }
$hostArgs = @($proj, $mapArg, "-port=$Port", "-abslog=`"$hostLog`"", "-ExecCmds=`"pike.net.autotest $Mode`"") + $common
$procs = @()
$hostProc = Start-Process $exe -ArgumentList $hostArgs -PassThru -WindowStyle Hidden
$procs += $hostProc
Start-Sleep 12
$clientLogs = @()
for ($i = 1; $i -le $Clients; $i++) {
    $cl = Join-Path $logDir ("net_client{0}.log" -f $i)
    $clientLogs += $cl
    $joinArg = if ($Sessions) { $Map } else { "127.0.0.1:$Port" }
    $cArgs = @($proj, $joinArg, "-PikeNetSeed=$Mode", "-PikeNetClient=$i", "-abslog=`"$cl`"", "-ExecCmds=`"pike.net.autotest $Mode`"") + $common
    $procs += Start-Process $exe -ArgumentList $cArgs -PassThru -WindowStyle Hidden
    Start-Sleep 4
}
$allLogs = @($hostLog) + $clientLogs
$start = Get-Date
$done = $false
$reconnectStarted = $false
while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep 3
    # Mode 5: a client prints "NetTest: RECONNECT NOW" right before it quits; start a replacement client (same slot index) once.
    if ($Mode -eq 5 -and -not $reconnectStarted) {
        foreach ($l in $clientLogs) {
            if ((Test-Path $l) -and (Select-String -Path $l -Pattern "NetTest: RECONNECT NOW" -Quiet)) {
                $rl = Join-Path $logDir "net_client_reconnect.log"
                $idx = [int][regex]::Match($l, 'net_client(\d+)\.log').Groups[1].Value
                $rArgs = @($proj, "127.0.0.1:$Port", "-PikeNetSeed=$Mode", "-PikeNetClient=$idx", "-PikeNetReconnect=1", "-abslog=`"$rl`"", "-ExecCmds=`"pike.net.autotest $Mode`"") + $common
                Start-Sleep 2
                $procs += Start-Process $exe -ArgumentList $rArgs -PassThru -WindowStyle Hidden
                $allLogs += $rl
                $reconnectStarted = $true
                break
            }
        }
    }
    $count = 0
    foreach ($l in $allLogs) {
        if ((Test-Path $l) -and (Select-String -Path $l -Pattern "NetTest: DONE" -Quiet)) { $count++ }
    }
    if ($count -eq $allLogs.Count) { $done = $true; break }
}
Start-Sleep 2
foreach ($p in $procs) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
Write-Output ("=== NET MODE {0} done={1} ({2:N0}s)" -f $Mode, $done, ((Get-Date) - $start).TotalSeconds)
foreach ($l in $allLogs) {
    Write-Output ("--- " + (Split-Path $l -Leaf))
    if (Test-Path $l) {
        Select-String -Path $l -Pattern "NetTest:|Error:" | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[^\]]*\]', '' } | Select-Object -Last 25
    } else { Write-Output "NO LOG" }
}
