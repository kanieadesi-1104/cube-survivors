param([Parameter(Mandatory)][string]$BuildReport)

$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath (Split-Path -Parent $PSScriptRoot)).FullName
$report = Get-Content -LiteralPath $BuildReport -Encoding utf8 -Raw | ConvertFrom-Json
$build = [IO.Path]::GetFullPath((Join-Path $root 'Build'))
$pool = Join-Path $build 'Candidates'
$live = Join-Path $build 'WindowsDemo'
$backup = Join-Path $build ('Previous-' + (Get-Date -Format yyyyMMdd-HHmmss-fff))
$stage = (Get-Item -LiteralPath $report.output).FullName
if ((Split-Path -Parent $stage) -ne $pool -or (Split-Path -Parent $live) -ne $build -or (Split-Path -Parent $backup) -ne $build) {
    throw 'Expected a package under this checkout Build/Candidates.'
}
foreach ($folder in @($build,$pool,$stage,$live)) {
    if ((Test-Path -LiteralPath $folder) -and ((Get-Item -LiteralPath $folder).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Refusing to swap a linked build directory: $folder"
    }
}
if ($report.artifacts.Count -lt 3 -or 'UE5_RogueliteDemo.exe' -notin $report.artifacts.name) { throw 'Incomplete package report.' }
foreach ($item in $report.artifacts) {
    $file = [IO.Path]::GetFullPath((Join-Path $stage $item.name))
    if (!$file.StartsWith($stage + '\', [StringComparison]::OrdinalIgnoreCase) -or
        (Get-FileHash -LiteralPath $file).Hash -ne $item.sha256) { throw "Candidate changed: $file" }
}
$oldSaves = Join-Path $live 'UE5_RogueliteDemo/Saved'
$newSaves = Join-Path $stage 'UE5_RogueliteDemo/Saved'
if (Test-Path -LiteralPath $newSaves) { throw 'Candidate contains a user profile. Validate with -UserDir outside the package.' }
if (Test-Path -LiteralPath $oldSaves) {
    foreach ($part in @('Config','SaveGames')) {
        $source = Join-Path $oldSaves $part
        if (Test-Path -LiteralPath $source) {
            New-Item -ItemType Directory -Path $newSaves -Force | Out-Null
            Copy-Item -LiteralPath $source -Destination $newSaves -Recurse
        }
    }
}
if (Test-Path -LiteralPath $live) { Move-Item -LiteralPath $live -Destination $backup }
try {
    Move-Item -LiteralPath $stage -Destination $live
} catch {
    if ((Test-Path -LiteralPath $backup) -and !(Test-Path -LiteralPath $live)) {
        Move-Item -LiteralPath $backup -Destination $live
    }
    throw
}
Write-Host "Windows package: $live"
if (Test-Path -LiteralPath $backup) { Write-Host "Previous package preserved: $backup" }
