param(
    [switch]$ImportMVPContent,
    [string]$EngineRoot,
    [ValidateRange(1,128)][int]$MaxActions = 3
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ProjectBuild.ps1')
$context = Get-CubeBuildContext $EngineRoot
$report = New-CubeBuildReport $context.Root 'Editor'
$log = Join-Path $report 'Editor.log'
Write-Host "Building UE $($context.Version) in $($context.Root). Log: $log"
& $context.Build UE5_RogueliteDemoEditor Win64 Development "-Project=$($context.Project)" -WaitMutex -NoHotReloadFromIDE "-MaxParallelActions=$MaxActions" *> $log
$code = $LASTEXITCODE
if ($code -ne 0) {
    Get-Content -LiteralPath $log -Tail 100
    throw "Editor build failed ($code)."
}
if ($ImportMVPContent) {
    $script = Join-Path $PSScriptRoot 'CreateMVPContent.py'
    $importLog = Join-Path $report 'Import.log'
    & $context.Editor $context.Project -run=pythonscript "-script=$script" -unattended -nop4 -nosplash -nullrhi *> $importLog
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $importLog -Tail 100
        throw 'UE Python content import failed.'
    }
}
$dll = Join-Path $context.Root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll'
Write-CubeBuildReport $context 'Development Editor' $report $context.Root @($dll)
Get-Content -LiteralPath $log -Tail 6
