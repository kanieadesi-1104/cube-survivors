param([ValidatePattern('^[A-Za-z0-9][A-Za-z0-9-]{0,79}$')][string]$Report = ('PlayerData-' + (Get-Date -Format yyyyMMdd-HHmmss-fff)))
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'PlayerData.ps1')
$base = Join-Path (Split-Path -Parent $PSScriptRoot) "Saved/Validation/$Report"
if (Test-Path -LiteralPath $base) { throw "Report exists: $base" }
$source = Join-Path $base 'Old/Saved'
$fresh = Join-Path $base 'New/Saved'
$current = Join-Path $base 'Current/Saved'
$items = @('Config/Windows/GameUserSettings.ini','SaveGames/Survey/Slot1-A.sav','SaveGames/Survey/Slot1-B.sav',
           'SaveGames/Survey/Slot2-B.sav','SaveGames/Survey/Slot3-A.sav')
$other = @('Logs/Last.log','SaveGames/Survey/Slot2-A.sav.tmp','Config/CrashReportClient/CrashReportClient.ini')
$checks = [Collections.Generic.List[string]]::new()
function Add-CubeDataFixture {
    param([string]$Root,[string]$Name,[string]$Label)
    $path = Join-Path $Root $Name
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    [IO.File]::WriteAllText($path,"$Label/$Name")
}
function Confirm-CubeDataFixture {
    param([string]$Root,[string]$Name,[string]$Label)
    $path = Join-Path $Root $Name
    if (!$Label) {
        if (Test-Path -LiteralPath $path) { throw "Unexpected file $path" }
    } elseif ([IO.File]::ReadAllText($path) -cne "$Label/$Name") { throw "Unexpected contents $path" }
    $checks.Add(([IO.Path]::GetRelativePath($base,$path))+" $Label")
}
foreach ($name in ($items + $other)) { Add-CubeDataFixture $source $name 'old' }
Copy-CubePlayerData $source $fresh
foreach ($name in $items) { Confirm-CubeDataFixture $fresh $name 'old' }
foreach ($name in $other) { Confirm-CubeDataFixture $fresh $name '' }
foreach ($name in @($items[0],$items[2],'SaveGames/Survey/Slot2-A.sav')) {
    Add-CubeDataFixture $current $name 'current'
}
1..2 | ForEach-Object { Copy-CubePlayerData $source $current }
Confirm-CubeDataFixture $current $items[0] 'current'
Confirm-CubeDataFixture $current $items[1] ''
Confirm-CubeDataFixture $current $items[2] 'current'
Confirm-CubeDataFixture $current 'SaveGames/Survey/Slot2-A.sav' 'current'
Confirm-CubeDataFixture $current $items[3] ''
Confirm-CubeDataFixture $current $items[4] 'old'
foreach ($name in ($items + $other)) { Confirm-CubeDataFixture $source $name 'old' }
$result = [ordered]@{
    Passed=$true
    Scope='Synthetic bytes, transfer policy, no real user directories or game parsing.'
    Module=(Get-FileHash -LiteralPath (Join-Path $PSScriptRoot 'PlayerData.ps1')).Hash
    Cases=$checks.Count
    Values=$checks
}
$result | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $base 'Transfer.json') -Encoding utf8
Write-Host "Checked $($checks.Count) files: $base"
