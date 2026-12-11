param([switch]$CandidateOnly)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = 'D:\UE5_RogueliteDemoBuild'
$engineRoot = 'D:\UE5\UE_5.8\UE_5.8'
$projectFile = 'UE5_RogueliteDemo.uproject'
$runUat = Join-Path $engineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
$archiveRoot = Join-Path $buildRoot 'Build\WindowsDemo'

if (-not (Test-Path -LiteralPath $runUat)) {
    throw "RunUAT.bat not found: $runUat"
}

New-Item -ItemType Directory -Force -Path $buildRoot | Out-Null
Copy-Item -LiteralPath (Join-Path $projectRoot $projectFile) -Destination $buildRoot -Force
foreach ($directory in @('Config', 'Content', 'Source', 'SourceAssets')) {
    $source = Join-Path $projectRoot $directory
    if (Test-Path -LiteralPath $source) {
        $staged = Join-Path $buildRoot $directory
        & robocopy $source $staged /E /R:2 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "Could not stage $directory for packaging (robocopy $LASTEXITCODE)." }
    }
}
foreach ($legacyTarget in @('Source\TP_ThirdPerson.Target.cs', 'Source\TP_ThirdPersonEditor.Target.cs')) {
    $legacyPath = Join-Path $buildRoot $legacyTarget
    if (Test-Path -LiteralPath $legacyPath) {
        Remove-Item -LiteralPath $legacyPath -Force
    }
}
$unusedInputConfig = Join-Path $buildRoot 'Config\config.ini'
if (Test-Path -LiteralPath $unusedInputConfig) {
    Remove-Item -LiteralPath $unusedInputConfig -Force
}

$log = Join-Path $buildRoot 'Saved\Logs\PackageMVP.log'
New-Item -ItemType Directory -Force -Path (Split-Path $archiveRoot) | Out-Null
& $runUat BuildCookRun `
    "-project=$(Join-Path $buildRoot $projectFile)" `
    -noP4 -platform=Win64 -clientconfig=Development `
    -build -cook -stage -pak -archive -unattended `
    -ubtargs=-NoHotReloadFromIDE `
    -map=/Game/Roguelite/Maps/RogueliteArena `
    "-archivedirectory=$archiveRoot" *> $log
$exitCode = $LASTEXITCODE
if ($exitCode -ne 0) {
    Get-Content -LiteralPath $log -Tail 120
    throw "Windows demo package failed with exit code $exitCode"
}

# UAT may archive flat or under Windows. Publish the current stage so an older
# archive with the same executable cannot contribute stale content or nested builds.
$windowsStage = Join-Path $buildRoot 'Saved/StagedBuilds/Windows'
$relativeGame = 'UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo.exe'
$stagedHash = (Get-FileHash -LiteralPath (Join-Path $windowsStage $relativeGame)).Hash
$windowsArchive = @($archiveRoot, (Join-Path $archiveRoot 'Windows')) | Where-Object {
    $gameBinary = Join-Path $_ $relativeGame
    (Test-Path -LiteralPath $gameBinary) -and (Get-FileHash -LiteralPath $gameBinary).Hash -eq $stagedHash
} | Select-Object -First 1
if (!$windowsArchive) { throw "No archive matches the staged Windows game under $archiveRoot" }
$guide = Join-Path $projectRoot 'docs/play.md'
Copy-Item -LiteralPath $guide -Destination (Join-Path $windowsStage '操作指南.md') -Force
Copy-Item -LiteralPath $guide -Destination (Join-Path $windowsStage 'README.txt') -Force
Copy-Item -LiteralPath $guide -Destination (Join-Path $windowsArchive '操作指南.md') -Force
Copy-Item -LiteralPath $guide -Destination (Join-Path $windowsArchive 'README.txt') -Force

$deliverableRoot = Join-Path $projectRoot 'Build/WindowsDemo'
if ($CandidateOnly) {
    Write-Host "Windows candidate ready for gameplay verification: $windowsStage"
    return
}
New-Item -ItemType Directory -Force -Path $deliverableRoot | Out-Null
& robocopy $windowsStage $deliverableRoot /E /R:2 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "Could not publish playable Windows files (robocopy $LASTEXITCODE)." }
Write-Host "Packaged Windows demo: ${deliverableRoot}"

