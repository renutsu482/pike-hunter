# Takes review screenshots (1280x720) of one lake level so Claude can look at the result.
# Usage:  powershell -File Tools\capture_lake_review.ps1 -Lake lake_02     (lake_01 | lake_02 | lake_03)
# Opens the normal editor window for ~1-2 minutes (needs the GPU), then quits it. Editor must be CLOSED before.
# Result: PNGs copied to PikeHunter\Saved\LakeReview\<lake>\
param([string]$Lake = "lake_02")
$repo = Split-Path -Parent $PSScriptRoot
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { Write-Error "Unreal Editor is running. Close it first."; exit 2 }
$editor = "D:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
$project = Join-Path $repo "PikeHunter\PikeHunter.uproject"
$script = (Join-Path $repo "Tools\ue_python\capture_lake_review.py") -replace "\\", "/"
$maps = @{ "lake_01" = "/Game/Lake/Lvl_Lake01"; "lake_02" = "/Game/Lake/Lvl_Lake02"; "lake_03" = "/Game/Lake/Lvl_Lake03" }
$env:PIKE_LAKE = $Lake
$start = Get-Date
$p = Start-Process -FilePath $editor -ArgumentList "`"$project`"", $maps[$Lake], "-unattended", "-nosplash", "-RenderOffScreen", "-nosplash", "-ExecCmds=`"py $script`"" -PassThru -WindowStyle Hidden
if (-not $p.WaitForExit(420000)) { Write-Warning "timeout, killing editor"; Stop-Process -Id $p.Id -Force }
$out = Join-Path $repo "PikeHunter\Saved\LakeReview\$Lake"
New-Item -ItemType Directory -Force -Path $out | Out-Null
$files = Get-ChildItem (Join-Path $repo "PikeHunter\Saved\Screenshots") -Recurse -Filter "review_${Lake}_*.png" -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $start }
foreach ($f in $files) { Copy-Item $f.FullName $out -Force }
"{0} shots copied to {1}" -f @($files).Count, $out
Select-String -Path (Join-Path $repo "PikeHunter\Saved\Logs\PikeHunter.log") -Pattern "capture_lake_review" | Select-Object -Last 20 | ForEach-Object { $_.Line }
