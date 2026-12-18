$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$root = $PSScriptRoot
$dir = Join-Path $root 'Library_ZIPs'
$libs = Get-Content -Raw (Join-Path $dir 'versions.json') | ConvertFrom-Json
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
function Test-LibraryArchive($path, $lib) {
    $zip = [IO.Compression.ZipFile]::OpenRead($path)
    try {
        $entries = @($zip.Entries | Where-Object { $_.FullName -match '^[^/]+/library\.properties$' })
        if ($entries.Count -ne 1) { throw "Unexpected archive layout: $($lib.file)" }
        $reader = New-Object IO.StreamReader($entries[0].Open())
        try { $props = $reader.ReadToEnd() } finally { $reader.Dispose() }
        $expectedName = [regex]::Escape($lib.name)
        $expectedVersion = [regex]::Escape($lib.version)
        if ($props -notmatch "(?m)^name=$expectedName\s*$" -or $props -notmatch "(?m)^version=$expectedVersion\s*$") {
            throw "Library name or version mismatch: $($lib.file)"
        }
    } finally { $zip.Dispose() }
}
$hashes = @()
foreach ($lib in $libs) {
    $path = Join-Path $dir $lib.file
    $temp = "$path.part"
    Write-Host "Downloading $($lib.name) $($lib.version)..."
    try {
        Invoke-WebRequest -Uri $lib.url -OutFile $temp -UseBasicParsing -TimeoutSec 120
        Test-LibraryArchive $temp $lib
        Move-Item -LiteralPath $temp -Destination $path -Force
    } finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force } }
    $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $path).Hash.ToLowerInvariant()
    $hashes += "$hash  $($lib.file)"
}
$hashes | Set-Content -Encoding ascii (Join-Path $dir 'SHA256SUMS.txt')
$out = Join-Path (Split-Path $root -Parent) 'PocketGPT_v2.12_With_All_Library_ZIPs.zip'
$tmp = "$out.part"
if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force }
try {
    [IO.Compression.ZipFile]::CreateFromDirectory($root, $tmp, [IO.Compression.CompressionLevel]::Optimal, $true)
    Move-Item -LiteralPath $tmp -Destination $out -Force
} finally { if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force } }
Write-Host "Complete archive: $out"
