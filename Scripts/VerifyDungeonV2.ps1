param(
    [ValidateSet('All', 'Structure', 'Manual', 'Faults', 'Play')][string]$Suite = 'All',
    [int[]]$Seeds = (1001..1020),
    [int[]]$PlaySeeds = @(1001, 1011, 1019),
    [ValidateSet('Auto', 'swordfighter', 'gunner')][string]$PlayRole = 'Auto',
    [ValidateRange(1, 20)][int]$FirstPlayRepeat = 2,
    [string]$Executable = '',
    [string]$Project = '',
    [string]$ReportName = 'DungeonV2Verification',
    [switch]$Rendered,
    [string[]]$ExtraArguments = @()
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable = Join-Path $projectRoot 'Build\WindowsDemo\UE5_RogueliteDemo\Binaries\Win64\UE5_RogueliteDemo.exe' }
if (!(Test-Path -LiteralPath $Executable)) { throw "Executable not found: $Executable" }
$isEditor = [IO.Path]::GetFileName($Executable) -like 'UnrealEditor*'
if ($isEditor -and !$Project) { $Project = Join-Path $projectRoot 'UE5_RogueliteDemo.uproject' }
$output = Join-Path (Join-Path $projectRoot 'Saved') $ReportName
New-Item -ItemType Directory -Force -Path $output | Out-Null
$jobs = [Collections.Generic.List[object]]::new()
if ($Suite -in @('All', 'Structure')) {
    foreach ($seed in ($Seeds | Select-Object -Unique)) { $jobs.Add([pscustomobject]@{ Name="Structure-$seed"; Mode='dungeonverify'; Seed=$seed; Role='swordfighter'; Repeat=1; Limit=100 }) }
}
if ($Suite -in @('All', 'Manual')) { $jobs.Add([pscustomobject]@{ Name='Manual-Inputs'; Mode='manualverify'; Seed=1001; Role='swordfighter'; Repeat=1; Limit=150 }) }
if ($Suite -in @('All', 'Faults')) { $jobs.Add([pscustomobject]@{ Name='Room-Boundaries'; Mode='dungeonfaults'; Seed=1001; Role='swordfighter'; Repeat=1; Limit=150 }) }
if ($Suite -in @('All', 'Play')) {
    $index = 0
    foreach ($seed in ($PlaySeeds | Select-Object -Unique)) {
        $role = if ($PlayRole -ne 'Auto') { $PlayRole } elseif ($index % 2) { 'gunner' } else { 'swordfighter' }
        $repeat = if ($index -eq 0) { $FirstPlayRepeat } else { 1 }
        $jobs.Add([pscustomobject]@{ Name="Play-$seed-$role"; Mode='dungeonplayverify'; Seed=$seed; Role=$role; Repeat=$repeat; Limit=($repeat * 760 + 90) })
        $index++
    }
}
$results = [Collections.Generic.List[object]]::new()
foreach ($job in $jobs) {
    $log = Join-Path $output ($job.Name + '.log')
    $arguments = @()
    if ($isEditor) { $arguments += @("`"$Project`"", '-game') }
    $arguments += @('-unattended', '-nosplash', '-nosound', "-$($job.Mode)", "-seed=$($job.Seed)", "-role=$($job.Role)", "-repeat=$($job.Repeat)", '-ExecCmds="t.MaxFPS 60"', "-abslog=`"$log`"")
    if ($Rendered) { $arguments += @('-windowed', '-ResX=1280', '-ResY=720') } else { $arguments += '-nullrhi' }
    $arguments += $ExtraArguments
    Write-Host "Starting $($job.Name)"
    $process = Start-Process -FilePath $Executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $started = Get-Date
    $timedOut = $false
    while (!$process.HasExited) {
        if (((Get-Date) - $started).TotalSeconds -gt $job.Limit) { $timedOut = $true; $process.Kill(); break }
        Start-Sleep -Milliseconds 500
        $process.Refresh()
    }
    $process.WaitForExit()
    $content = if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw } else { '' }
    $prefix = if ($job.Mode -eq 'manualverify') { 'MANUAL_V2' } else { 'DUNGEON_V2' }
    $complete = $content -match "$prefix COMPLETE failures=0"
    $failure = $content -match '(MANUAL_V2|DUNGEON_V2) FAIL|Fatal error:|Assertion failed:|Handled ensure'
    $signature = ''; $fallback = $null
    if ($content -match 'DUNGEON_V2 GENERATION seed=\d+ rooms=\d+ fallback=(\d) signature=([0-9a-f]+)') { $fallback = [int]$Matches[1]; $signature = $Matches[2] }
    $passed = !$timedOut -and $process.ExitCode -eq 0 -and $complete -and !$failure
    $results.Add([pscustomobject]@{ Name=$job.Name; Mode=$job.Mode; Seed=$job.Seed; Role=$job.Role; Repeat=$job.Repeat; Passed=$passed; ExitCode=$process.ExitCode; TimedOut=$timedOut; Signature=$signature; Fallback=$fallback; Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2); Log=$log })
    $results | Export-Csv -LiteralPath (Join-Path $output 'Results.csv') -NoTypeInformation -Encoding utf8
    $results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $output 'Results.json') -Encoding utf8
    Write-Host "$($job.Name): $passed (exit $($process.ExitCode))"
}
$structure = @($results | Where-Object Mode -eq 'dungeonverify')
$plays = @($results | Where-Object Mode -eq 'dungeonplayverify')
$diversity = @($structure | Where-Object Signature | Select-Object -ExpandProperty Signature -Unique).Count
$completeMatrix = $Suite -eq 'All' -and $structure.Count -ge 20 -and $diversity -gt 1 -and $plays.Count -ge 3 -and @($plays.Role | Select-Object -Unique).Count -ge 2
$summary = [ordered]@{ Runs=$results.Count; Failures=@($results | Where-Object { !$_.Passed }).Count; StructuralSeeds=$structure.Count; DistinctSignatures=$diversity; FallbackCount=@($structure | Where-Object Fallback -eq 1).Count; PlaySeeds=$plays.Count; FullMatrixExecuted=$completeMatrix }
$summary | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'Summary.json') -Encoding utf8
Write-Host ($summary | ConvertTo-Json -Compress)
if ($summary.Failures -gt 0 -or ($Suite -eq 'All' -and !$completeMatrix) -or ($structure.Count -gt 1 -and $diversity -lt 2)) { exit 1 }
exit 0
