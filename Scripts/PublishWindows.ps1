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
& (Join-Path $PSScriptRoot 'VerifyWindows.ps1') -BuildReport $BuildReport -Package $stage
$oldSaves = Join-Path $live 'UE5_RogueliteDemo/Saved'
$newSaves = Join-Path $stage 'UE5_RogueliteDemo/Saved'
if (Test-Path -LiteralPath $newSaves) { throw 'Candidate contains a user profile. Validate with -UserDir outside the package.' }
. (Join-Path $PSScriptRoot 'PlayerData.ps1')
if (Get-Process -Name 'CubeSurvivors','UE5_RogueliteDemo*' -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($live+'\',[StringComparison]::OrdinalIgnoreCase) }) {
    throw 'Close the previous local game before replacing its directory.'
}
# UE desktop Shipping defaults to local AppData. Development uses the package.
$destination = if ($report.configuration -eq 'Shipping') {
    Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'UE5_RogueliteDemo/Saved'
} else { $newSaves }
Copy-CubePlayerData -SourceSaved $oldSaves -DestinationSaved $destination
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
