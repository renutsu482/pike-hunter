# Gather / export / import / compile PikeHunter localization (editor must be closed).
# Usage:
#   powershell -File Tools\gather_localization.ps1                  # full pipeline (gather+export)
#   powershell -File Tools\gather_localization.ps1 -Step Compile     # compile only
#   powershell -File Tools\gather_localization.ps1 -Step Import      # import PO then compile
#   powershell -File Tools\gather_localization.ps1 -Step All         # gather, export, import, compile
param(
    [ValidateSet("Gather", "Export", "Import", "Compile", "All")]
    [string]$Step = "Gather"
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
$editorCmd = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$project = Join-Path $repo "PikeHunter\PikeHunter.uproject"
$logDir = Join-Path $repo "PikeHunter\Saved\Logs"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null

if (Get-Process UnrealEditor* -ErrorAction SilentlyContinue) {
    Write-Error "Unreal Editor is running. Close it first."
    exit 2
}

function Invoke-GatherText([string]$ConfigRel, [string]$LogName) {
    $config = "Config/Localization/$ConfigRel"
    $logFull = Join-Path $logDir $LogName
    Write-Host "=== GatherText $ConfigRel ==="
    & $editorCmd $project `
        "-run=GatherText" `
        "-config=$config" `
        "-SCCProvider=None" `
        "-Unattended" `
        "-LogLocalizationConflicts" `
        "-nosplash" `
        "-stdout" `
        "-FullStdOutLogOutput" `
        *> $logFull
    $code = $LASTEXITCODE
    Select-String -Path $logFull -Pattern "Error:|Warning:|LogGatherText|LogLocalization|Success|Failed|Commandlet" |
        ForEach-Object { $_.Line } | Select-Object -Last 40
    if ($code -ne 0) {
        Write-Error "GatherText failed ($ConfigRel) exit=$code — see $logFull"
    }
    return $code
}

$steps = @()
switch ($Step) {
    "Gather"  { $steps = @("Gather") }
    "Export"  { $steps = @("Export") }
    "Import"  { $steps = @("Import", "Compile") }
    "Compile" { $steps = @("Compile") }
    "All"     { $steps = @("Gather", "Export", "Import", "Compile") }
}

foreach ($s in $steps) {
    switch ($s) {
        "Gather"  { Invoke-GatherText "PikeHunter_Gather.ini"  "loc_gather.log" }
        "Export"  { Invoke-GatherText "PikeHunter_Export.ini"  "loc_export.log" }
        "Import"  { Invoke-GatherText "PikeHunter_Import.ini"  "loc_import.log" }
        "Compile" { Invoke-GatherText "PikeHunter_Compile.ini" "loc_compile.log" }
    }
}

Write-Host "Done. Loc root: PikeHunter\Content\Localization\PikeHunter"
exit 0
