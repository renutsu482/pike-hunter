# Prepares Fab (Quixel Megascans) downloads for import: copies the FBX, and copies only the texture maps we use,
# resized to 2K so the project and the GitHub LFS quota stay small.
# Output goes to PikeHunter\Saved\FabStaging (git-ignored). Run once after downloading, safe to re-run.
Add-Type -AssemblyName System.Drawing

$vault = "C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\FabLibrary"
$repo = Split-Path -Parent $PSScriptRoot
$staging = Join-Path $repo "PikeHunter\Saved\FabStaging"
$maxSize = 2048
$keep = @("BaseColor", "Normal", "Roughness", "AO")     # maps we import

function Save-Resized($srcFile, $dstFile, $size) {
    $img = [System.Drawing.Image]::FromFile($srcFile)
    try {
        $w = [Math]::Min($img.Width, $size); $h = [Math]::Min($img.Height, $size)
        $bmp = New-Object System.Drawing.Bitmap($w, $h)
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.DrawImage($img, 0, 0, $w, $h)
        $g.Dispose()
        $enc = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
        $params = New-Object System.Drawing.Imaging.EncoderParameters(1)
        $params.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]92)
        $bmp.Save($dstFile, $enc, $params)
        $bmp.Dispose()
    } finally { $img.Dispose() }
}

$jobs = @(
    @{ Name = "Granite_Rock";                   Dir = "Granite_Rock-d1777536\fbx\high" },
    @{ Name = "Nordic_Forest_Cluster_Rock_Small"; Dir = "Nordic_Forest_Cluster_Rock_Small-f186c225\fbx\high" },
    @{ Name = "Mossy_Rock_Formation";           Dir = "Mossy_Rock_Formation-3acf7891\fbx\high" },
    @{ Name = "Forest_Floor";                   Dir = "Forest_Floor-dae56d09\texture-set" }
)

foreach ($j in $jobs) {
    $src = Get-ChildItem -Path (Join-Path $vault $j.Dir) -Directory -Filter "*_extracted" | Select-Object -First 1
    if (-not $src) { Write-Warning "missing: $($j.Dir)"; continue }
    $dst = Join-Path $staging $j.Name
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    foreach ($f in Get-ChildItem -Path $src.FullName -File) {
        if ($f.Extension -ieq ".fbx") {
            Copy-Item $f.FullName (Join-Path $dst ($j.Name + ".fbx")) -Force
        }
        elseif ($f.Extension -ieq ".jpg") {
            $map = $keep | Where-Object { $f.BaseName -like "*_$_" } | Select-Object -First 1
            if ($map) { Save-Resized $f.FullName (Join-Path $dst ($j.Name + "_" + $map + ".jpg")) $maxSize }
        }
    }
    $size = [Math]::Round(((Get-ChildItem $dst -Recurse -File | Measure-Object Length -Sum).Sum) / 1MB, 1)
    "{0}: {1} files, {2} MB" -f $j.Name, (Get-ChildItem $dst -File).Count, $size
}
