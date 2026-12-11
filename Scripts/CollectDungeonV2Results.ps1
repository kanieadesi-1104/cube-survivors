param([string]$Prefix = 'DungeonV2-Release')
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$rows = foreach ($suite in @('Manual','Faults','Structure','Sword1001','Gun1011','Sword1019','Fallback')) {
    $csv = Join-Path $root "Saved\$Prefix-$suite\Results.csv"
    foreach ($result in (Import-Csv -LiteralPath $csv)) {
        $log = Get-Content -LiteralPath $result.Log -Raw
        $completed = 0
        if ($log -match 'COMPLETE failures=0.*completed_runs=(\d+)') { $completed = [int]$Matches[1] }
        [pscustomobject]@{
            Suite=$suite; Name=$result.Name; Seed=[int]$result.Seed; Role=$result.Role
            Passed=($result.Passed -eq 'True' -and $result.ExitCode -eq '0' -and $result.TimedOut -eq 'False' -and $log -match '(MANUAL_V2|DUNGEON_V2) COMPLETE failures=0' -and $log -notmatch '(MANUAL_V2|DUNGEON_V2) FAIL|Fatal error:|Assertion failed:|Handled ensure')
            Checks=([regex]::Matches($log,'(MANUAL_V2|DUNGEON_V2) PASS')).Count
            CompletedRuns=$completed; Signature=$result.Signature; Fallback=$result.Fallback
            Seconds=[double]$result.Seconds; Log=$result.Log
        }
    }
}
$structure = @($rows | Where-Object Suite -eq 'Structure')
$normal = @($rows | Where-Object Suite -in @('Sword1001','Gun1011','Sword1019'))
$fallback = @($rows | Where-Object Suite -eq 'Fallback')
$summary = [ordered]@{
    Recorded=(Get-Date).ToString('o'); Prefix=$Prefix; Runs=@($rows).Count
    FailedRuns=@($rows | Where-Object { !$_.Passed }).Count
    ManualChecks=($rows | Where-Object Suite -eq 'Manual').Checks
    RoomBoundaryChecks=($rows | Where-Object Suite -eq 'Faults').Checks
    StructuralSeeds=$structure.Count
    DistinctLayoutSignatures=@($structure.Signature | Select-Object -Unique).Count
    RandomFallbacks=@($structure | Where-Object Fallback -eq '1').Count
    NormalPlaySeeds=@($normal.Seed | Select-Object -Unique).Count
    Roles=@($normal.Role | Select-Object -Unique)
    CompletedPlaythroughs=($rows | Measure-Object CompletedRuns -Sum).Sum
    ContinuousTwoRuns=(@($normal | Where-Object CompletedRuns -ge 2).Count -gt 0)
    ForcedFallbackPassed=($fallback.Count -eq 1 -and $fallback[0].Passed -and $fallback[0].Fallback -eq '1' -and $fallback[0].CompletedRuns -ge 1)
}
$summary.AllAcceptanceSuitesPassed = $summary.FailedRuns -eq 0 -and $summary.ManualChecks -ge 32 -and $summary.RoomBoundaryChecks -ge 72 -and $summary.StructuralSeeds -ge 20 -and $summary.DistinctLayoutSignatures -gt 1 -and $summary.NormalPlaySeeds -ge 3 -and $summary.Roles.Count -eq 2 -and $summary.ContinuousTwoRuns -and $summary.ForcedFallbackPassed
$reportRoot = Join-Path $root 'Saved/Validation/ManualRooms'
New-Item -ItemType Directory -Path $reportRoot -Force | Out-Null
$rows | Export-Csv -LiteralPath (Join-Path $reportRoot 'TestResults.csv') -NoTypeInformation -Encoding utf8
$summary | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $reportRoot 'TestSummary.json') -Encoding utf8
$summary | ConvertTo-Json -Depth 5
if (!$summary.AllAcceptanceSuitesPassed) { exit 1 }
