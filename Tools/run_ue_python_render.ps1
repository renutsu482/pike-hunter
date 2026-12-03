# Runs a Python script inside a RENDERING (off-screen, hidden) Unreal Editor session. Use it for jobs that need the renderer, e.g. generating Water plugin meshes
# (UnrealEditor-Cmd cannot render, so the commandlet runner Tools\run_ue_python.ps1 is not enough for those).
# The script must quit the editor itself (unreal.SystemLibrary.execute_console_command(None, "QUIT_EDITOR")) when it is done.
# Usage:  powershell -File Tools\run_ue_python_render.ps1 -Script Tools\ue_python\build_water_bodies.py [-Map /Game/Lake/Lvl_Lake01] [-TimeoutSec 900]
# Rules:  Unreal Editor must be CLOSED. Log: PikeHunter\Saved\Logs\python_render.log (only "[tag]" script lines and errors are printed).
param(
    [Parameter(Mandatory = $true)][string]$Script,
    [string]$Map = "/Game/Lake/Lvl_Lake01",
    [int]$TimeoutSec = 900
)
$repo = Split-Path -Parent $PSScriptRoot
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { Write-Error "Unreal Editor is running. Close it first."; exit 2 }
$editor = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
$project = Join-Path $repo "PikeHunter\PikeHunter.uproject"
$scriptFull = (Resolve-Path (Join-Path $repo $Script)).Path -replace "\\", "/"
$log = Join-Path $repo "PikeHunter\Saved\Logs\python_render.log"
Remove-Item $log -Force -ErrorAction SilentlyContinue
# committed .uasset/.umap files are read-only (Git LFS lockable): unlock content so the script can save
$content = Join-Path $repo "PikeHunter\Content"
if (Test-Path $content) { attrib -R "$content\*" /S | Out-Null }
$p = Start-Process -FilePath $editor -ArgumentList "`"$project`"", $Map, "-unattended", "-nosplash", "-nosound", "-RenderOffScreen", "-log", "-abslog=`"$log`"", "-ExecCmds=`"py $scriptFull`"" -PassThru -WindowStyle Hidden
if (-not $p.WaitForExit($TimeoutSec * 1000)) { Write-Warning "timeout, killing editor"; Stop-Process -Id $p.Id -Force }
if (Test-Path $log) { Select-String -Path $log -Pattern 'LogPython: (Error|\[)|LogPython: Warning: .*(?<!Deprecat)|Fatal|Assertion' | Where-Object { $_.Line -notmatch 'Deprecat' } | ForEach-Object { $_.Line } }
