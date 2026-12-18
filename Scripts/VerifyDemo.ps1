param([int]$Seeds = 100, [int]$GameplaySeeds = 20, [int]$Parallel = 3, [string]$ReportName = 'Verification',
    [ValidateSet('Mixed', 'Route', 'Full', 'Combat', 'Experience', 'Feel')][string]$Suite = 'Mixed', [string[]]$ExtraArguments = @(),
    [string]$Executable)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable=Join-Path $root 'Build\WindowsDemo\UE5_RogueliteDemo\Binaries\Win64\UE5_RogueliteDemo.exe' }
$exe=(Get-Item -LiteralPath $Executable).FullName
if ($Seeds -lt 1 -or $Parallel -lt 1 -or ($ExtraArguments -match '^-UserDir')) { throw 'Use positive Seeds and Parallel. UserDir is allocated by the runner.' }
$sha=(Get-FileHash -LiteralPath $exe).Hash
$output = Join-Path (Join-Path $root 'Saved') $ReportName
New-Item -ItemType Directory -Force -Path $output | Out-Null
$pending = [System.Collections.Generic.List[object]]::new()
$results = [System.Collections.Generic.List[object]]::new()
$nextSeed = 1
while ($nextSeed -le $Seeds -or $pending.Count -gt 0) {
    while ($nextSeed -le $Seeds -and $pending.Count -lt $Parallel) {
        $mode = switch ($Suite) {
            'Route' { 'routeverify' }
            'Full' { 'fullverify' }
            'Combat' { 'combatverify' }
            'Experience' { 'experienceverify' }
            'Feel' { 'feelverify' }
            default { if ($nextSeed -le $GameplaySeeds) { 'mvpverify' } else { 'navverify' } }
        }
        $log = Join-Path $output "Seed-$nextSeed.log"
        $dir=Join-Path $output "Seed-$nextSeed-Profile"
        if ((Test-Path -LiteralPath $dir) -or (Test-Path -LiteralPath $log)) { throw "Use a fresh ReportName for seed $nextSeed" }
        $arguments = @('-nullrhi', '-unattended', "-$mode", "-seed=$nextSeed", '-ExecCmds="t.MaxFPS 60"', "-abslog=`"$log`"") + $ExtraArguments
        $arguments += ('-UserDir="'+$dir+'"')
        if ($Suite -ne 'Feel') { $arguments += '-nosound' }
        $process = Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
        $pending.Add([pscustomobject]@{ Seed=$nextSeed; Mode=$mode; Log=$log; Process=$process; Started=Get-Date })
        $nextSeed++
    }
    foreach ($job in @($pending.ToArray())) {
        $job.Process.Refresh()
        $limit = if ($Suite -eq 'Full') { 420 } elseif ($Suite -eq 'Route') { 180 } else { 90 }
        $timedOut = ((Get-Date) - $job.Started).TotalSeconds -gt $limit
        if ($job.Process.HasExited -or $timedOut) {
            if ($timedOut -and !$job.Process.HasExited) { $job.Process.Kill() }
            $job.Process.WaitForExit()
            $content = if (Test-Path -LiteralPath $job.Log) { Get-Content -LiteralPath $job.Log -Raw } else { '' }
            $passed = !$timedOut -and $content -match '(MVP_(VERIFY|FULL|COMBAT|EXPERIENCE)|COMBAT_FEEL) COMPLETE failures=0' -and $content -notmatch '(MVP_(VERIFY|FULL|COMBAT|EXPERIENCE)|COMBAT_FEEL) FAIL|Fatal error:|Handled ensure'
            $passed = $passed -and $job.Process.ExitCode -eq 0 -and $content -match 'LogExit: Exiting\.'
            $result = [pscustomobject]@{ Seed=$job.Seed; Mode=$job.Mode; Passed=$passed; TimedOut=$timedOut; Log=$job.Log; ExitCode=$job.Process.ExitCode; SHA256=$sha }
            $results.Add($result)
            $pending.Remove($job) | Out-Null
            Write-Host "Seed $($job.Seed) $($job.Mode): $passed"
            $results | Sort-Object Seed | Export-Csv -LiteralPath (Join-Path $output 'Results.csv') -NoTypeInformation -Encoding utf8
        }
    }
    Start-Sleep -Milliseconds 300
}
$failures = @($results | Where-Object { !$_.Passed })
Write-Host "Completed $($results.Count) seeds; failures=$($failures.Count). Results: $output"
if ($failures.Count -gt 0) { exit 1 }
exit 0
