param(
    [Parameter(Mandatory)][string]$BuildReport,
    [string]$Package
)
$ErrorActionPreference='Stop'
$root=(Get-Item -LiteralPath (Split-Path -Parent $PSScriptRoot)).FullName
$info=Get-Content -LiteralPath $BuildReport -Raw -Encoding utf8 | ConvertFrom-Json
if ($info.configuration -ne 'Shipping' -or !$info.commit -or $info.changes.Count) {
    throw 'A clean Shipping build from this checkout is required.'
}
if (!$Package) { $Package=$info.output }
$check = & (Join-Path $PSScriptRoot 'VerifyWindows.ps1') -BuildReport $BuildReport -Package $Package
if (!$check.Passed) { throw 'Package integrity failed.' }
$stage=$check.Path
if (Test-Path -LiteralPath (Join-Path $stage 'UE5_RogueliteDemo/Saved')) { throw 'Candidate contains user data.' }
$version = (Get-Content -LiteralPath (Join-Path $root 'Config/DefaultGame.ini') |
    Where-Object { $_ -match '^ProjectVersion=\d+\.\d+\.\d+$' } | Select-Object -First 1) -replace '^ProjectVersion=',''
if (!$version) { throw 'Cannot determine product version.' }
$tag = $info.commit.Substring(0,10)
$output = Join-Path $root "Build/Releases/Win64-$version-$tag"
if (Test-Path -LiteralPath $output) { throw "Release directory already exists: $output" }
$null = New-Item -ItemType Directory -Path $output
$zip = Join-Path $output "方块幸存者-$version-Win64.zip"
$temp = "$zip.partial"
$prefix = '方块幸存者/'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$entries = @{}
$encoding=[Text.UTF8Encoding]::new($false)
$archive = [IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Create,$encoding)
try {
    foreach ($artifact in $info.artifacts) {
        $path=Join-Path $stage $artifact.name
        $name=$prefix+$artifact.name
        $entries[$name]=$artifact
        $null=[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,$path,$name,[IO.Compression.CompressionLevel]::Optimal)
    }
} finally { $archive.Dispose() }
$reader = [IO.Compression.ZipFile]::Open($temp,[IO.Compression.ZipArchiveMode]::Read,$encoding)
try {
    foreach ($entry in $reader.Entries) {
        if (!$entries.ContainsKey($entry.FullName)) { throw "Unlisted or repeated file: $($entry.FullName)" }
        $artifact=$entries[$entry.FullName]
        $stream=$entry.Open()
        try { $actual=(Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
        finally { $stream.Dispose() }
        if ($actual -ne $artifact.sha256 -or $entry.Length -ne $artifact.bytes) {
            throw "Archive verification failed: $($entry.FullName)"
        }
        $entries.Remove($entry.FullName)
    }
} finally { $reader.Dispose() }
if ($entries.Count) { throw 'Missing files in the archive.' }
[IO.File]::Move($temp,$zip)
$hash=(Get-FileHash -LiteralPath $zip).Hash.ToLowerInvariant()
[IO.File]::WriteAllText("$zip.sha256","$hash  " + [IO.Path]::GetFileName($zip)+[Environment]::NewLine,$encoding)
$report=[ordered]@{
    Passed=$true; Version=$version; Files=$check.Files; Configuration=$info.configuration; Commit=$info.commit
    SHA256=$check.SHA256; Archive=$zip; ArchiveSHA256=$hash; Bytes=(Get-Item -LiteralPath $zip).Length
    Scope='All archived members, paths, lengths and byte hashes compared to the standalone Windows build report.'
}
$report | ConvertTo-Json | Set-Content -LiteralPath (Join-Path (Split-Path -Parent $BuildReport) 'Archive.json') -Encoding utf8
[pscustomobject]$report
