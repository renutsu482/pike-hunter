# Runs a Python script inside Unreal Editor WITHOUT opening the editor window (commandlet mode).
# Usage:  powershell -File Tools\run_ue_python.ps1 -Script Tools\ue_python\probe.py
# Rules:  Unreal Editor must be CLOSED (the commandlet loads the same project and files).
#         The script runs inside the `unreal` Python module. Logs go to PikeHunter\Saved\python_run.log.
param(
    [Parameter(Mandatory = $true)][string]$Script,
    [string]$Log = "PikeHunter\Saved\python_run.log"
)

$repo = Split-Path -Parent $PSScriptRoot
$editorCmd = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$project = Join-Path $repo "PikeHunter\PikeHunter.uproject"
$scriptFull = (Resolve-Path (Join-Path $repo $Script)).Path -replace "\\", "/"
$logFull = Join-Path $repo $Log

if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) {
    Write-Error "Unreal Editor is running. Close it first."
    exit 2
}

# Git LFS makes committed .uasset/.umap files read-only (lockable). Scripts rewrite our generated Lake content, so unlock it.
$lake = Join-Path $repo "PikeHunter\Content\Lake"
if (Test-Path $lake) { attrib -R "$lake\*" /S | Out-Null }

& $editorCmd $project -run=PythonScript -Script="$scriptFull" -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput *> $logFull
$code = $LASTEXITCODE
# Show only what matters: commandlet result, Python errors/warnings, and script messages that start with "[tag]".
Select-String -Path $logFull -Pattern 'LogPythonScriptCommandlet|LogPython: (Error|Warning)|LogPython: \[|Error:' | ForEach-Object { $_.Line }
exit $code
