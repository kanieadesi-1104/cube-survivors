param(
    [switch]$ImportMVPContent
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$buildRoot = 'D:\UE5_RogueliteDemoBuild'
$engineRoot = 'D:\UE5\UE_5.8\UE_5.8'
$projectFile = 'UE5_RogueliteDemo.uproject'
$engineCmd = Join-Path $engineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$buildBat = Join-Path $engineRoot 'Engine\Build\BatchFiles\Build.bat'

if (-not (Test-Path -LiteralPath $buildBat)) {
    throw "Unreal Engine 5.8 Build.bat not found: $buildBat"
}

New-Item -ItemType Directory -Force -Path $buildRoot | Out-Null
Copy-Item -LiteralPath (Join-Path $projectRoot $projectFile) -Destination $buildRoot -Force
foreach ($directory in @('Config', 'Content', 'Source', 'Scripts', 'SourceAssets')) {
    $source = Join-Path $projectRoot $directory
    if (Test-Path -LiteralPath $source) {
        Copy-Item -LiteralPath $source -Destination $buildRoot -Recurse -Force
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

& $buildBat UE5_RogueliteDemoEditor Win64 Development "-Project=$(Join-Path $buildRoot $projectFile)" -WaitMutex -FromMsBuild -NoHotReloadFromIDE
if ($LASTEXITCODE -ne 0) {
    throw "Unreal Editor build failed with exit code $LASTEXITCODE"
}

if ($ImportMVPContent) {
    $script = Join-Path $buildRoot 'Scripts\CreateMVPContent.py'
    $pythonLog = Join-Path $buildRoot 'Saved\Logs\MVPContentImport.stdout.log'
    & $engineCmd (Join-Path $buildRoot $projectFile) "-run=pythonscript" "-script=$script" -unattended -nop4 -nosplash -nullrhi *> $pythonLog
    $pythonExitCode = $LASTEXITCODE
    if ($pythonExitCode -ne 0) {
        Get-Content -LiteralPath $pythonLog -Tail 100
        throw "UE Python content import failed with exit code $pythonExitCode"
    }
}

# Source content in the main project is authoritative outside an explicit asset import.
$outputs = @('Binaries')
if ($ImportMVPContent) { $outputs += 'Content' }
foreach ($directory in $outputs) {
    $source = Join-Path $buildRoot $directory
    if (Test-Path -LiteralPath $source) {
        & robocopy $source (Join-Path $projectRoot $directory) /E /R:2 /W:1 /NFL /NDL /NJH /NJS /NP | Out-Null
        if ($LASTEXITCODE -ge 8) { throw "Failed to copy $directory (robocopy $LASTEXITCODE)" }
    }
}

Write-Host "UE5.8 editor build completed: $(Join-Path $projectRoot $projectFile)"
