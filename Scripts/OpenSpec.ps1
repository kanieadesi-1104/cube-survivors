# Repository-local entry point; tools live in the npm cache, not the game project.
$ErrorActionPreference = 'Stop'
$oldTelemetry = $env:OPENSPEC_TELEMETRY
$openSpecExit = 1
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $env:OPENSPEC_TELEMETRY = '0'
    & npm.cmd exec --yes --package=node@22.22.0 --package=@fission-ai/openspec@2.3.0 -- openspec @args
    $openSpecExit = $LASTEXITCODE
}
finally {
    $env:OPENSPEC_TELEMETRY = $oldTelemetry
    Pop-Location
}
exit $openSpecExit
