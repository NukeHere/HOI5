param(
    [string]$GameRoot = 'build/lan/verified',
    [string]$Stem = 'HOI5-0.0.9-lan'
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

if ($Stem -notmatch '^[A-Za-z0-9.-]+$') { throw 'Invalid archive name' }
$workspace = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$source = (Resolve-Path -LiteralPath (Join-Path $workspace $GameRoot)).Path
$scratch = Join-Path (Join-Path $workspace 'build') ('archive-verification-' + [Guid]::NewGuid().ToString('N'))
$variants = @(
    @{Name = "$Stem.zip"; Music = $true; Check = 'full' }
    @{Name = "$Stem-no-music.zip"; Music = $false; Check = 'no-music' }
)
foreach ($variant in $variants) {
    if (Test-Path -LiteralPath (Join-Path $workspace $variant.Name)) {
        throw "Archive already exists: $($variant.Name)"
    }
}
New-Item -ItemType Directory -Path $scratch | Out-Null

$files = foreach ($name in 'HOI5.exe', 'libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll', 'reference-map.txt') {
    Get-Item -LiteralPath (Join-Path $source $name)
}
$codecLicense = Join-Path $source 'LZ4-LICENSE.txt'
if (Test-Path -LiteralPath $codecLicense -PathType Leaf) { $files += Get-Item -LiteralPath $codecLicense }
$files += @(foreach ($folder in 'assets', 'data', 'music', 'visual-assets', 'visual-shaders') {
    Get-ChildItem -LiteralPath (Join-Path $source $folder) -File -Recurse
})
$sounds = Join-Path $source 'sounds'
if (Test-Path -LiteralPath $sounds -PathType Container) {
    $files += @(Get-ChildItem -LiteralPath $sounds -File -Recurse)
}
$runtime = @(foreach ($file in $files) {
    $name = $file.FullName.Substring($source.Length + 1).Replace('\', '/')
    [pscustomobject]@{
        Source = $file.FullName
        Entry = "HOI5/$name"
        Music = $name.StartsWith('music/')
        Hash = (Get-FileHash -LiteralPath $file.FullName).Hash
    }
})

$results = foreach ($variant in $variants) {
    $pack = @($runtime | Where-Object { $variant.Music -or -not $_.Music })
    $tempZip = Join-Path $scratch $variant.Name
    $zip = [IO.Compression.ZipFile]::Open($tempZip, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($file in $pack) {
            [IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $zip, $file.Source, $file.Entry, [IO.Compression.CompressionLevel]::Optimal) | Out-Null
        }
    } finally { $zip.Dispose() }

    $expanded = Join-Path $scratch $variant.Check
    [IO.Compression.ZipFile]::ExtractToDirectory($tempZip, $expanded)
    if (@(Get-ChildItem -LiteralPath $expanded -File -Recurse).Count -ne $pack.Count) {
        throw "Unexpected file count in $($variant.Name)"
    }
    foreach ($file in $pack) {
        if ((Get-FileHash -LiteralPath (Join-Path $expanded $file.Entry)).Hash -ne $file.Hash) {
            throw "Hash mismatch: $($file.Entry)"
        }
    }
    $game = Join-Path $expanded 'HOI5'
    if ((Test-Path -LiteralPath (Join-Path $game 'music')) -ne $variant.Music) {
        throw "Unexpected music directory in $($variant.Name)"
    }
    Push-Location -LiteralPath $game
    try {
        $version = & ./HOI5.exe --version
        if ($LASTEXITCODE -ne 0) { throw "Packaged game did not start: $($variant.Name)" }
        & ./HOI5.exe --check-map | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "Packaged map check failed: $($variant.Name)" }
        & ./HOI5.exe --check-lan-world (Join-Path $scratch "lan-$($variant.Check)") | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "Packaged LAN check failed: $($variant.Name)" }
    } finally { Pop-Location }
    [pscustomobject]@{
        Archive = Join-Path $workspace $variant.Name
        Temporary = $tempZip
        Bytes = (Get-Item -LiteralPath $tempZip).Length
        Files = $pack.Count
        Version = $version
        VerifiedGame = Join-Path $game 'HOI5.exe'
    }
}

foreach ($result in $results) { Move-Item -LiteralPath $result.Temporary -Destination $result.Archive }
$results | Select-Object Archive, Bytes, Files, Version, VerifiedGame | ConvertTo-Json
