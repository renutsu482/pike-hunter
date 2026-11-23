# Appends a short human readable status line to the live log that Recep watches (PikeHunter\Saved\cursor_live.log).
# Usage:  powershell -File Tools\log_status.ps1 -Text "Claude: baslangic testlerini kosturuyorum"
# Convention: lines starting with "NOW:" say what the team is doing right now in plain Turkish (e.g. "NOW: Olta modeli yapiliyor").
param(
    [Parameter(Mandatory = $true)][string]$Text,
    [string]$Log = "PikeHunter\Saved\cursor_live.log"
)
$repo = Split-Path -Parent $PSScriptRoot
$logFull = Join-Path $repo $Log
Add-Content -Path $logFull -Value ("[{0}] {1}" -f (Get-Date -Format "HH:mm:ss"), $Text) -Encoding utf8
