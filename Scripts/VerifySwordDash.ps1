param(
    [int[]]$Fps = @(30, 60, 120),
    [string]$Executable = '',
    [string]$Project = '',
    [string]$ReportName = 'SwordDashVerification',
    [switch]$Rendered,
    [switch]$Capture,
    [string]$ConsoleCommands = '',
    [string[]]$ExtraArguments = @()
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable = Join-Path $projectRoot 'Build\WindowsDemo\UE5_RogueliteDemo\Binaries\Win64\UE5_RogueliteDemo.exe' }
if (!(Test-Path -LiteralPath $Executable)) { throw "Executable not found: $Executable" }
if ($Capture -and !$Rendered) { throw '-Capture requires -Rendered.' }
if ($ExtraArguments -match '^-UserDir') { throw 'Each dash scene owns its own profile. Do not override UserDir.' }
$sha=(Get-FileHash -LiteralPath $Executable).Hash
$driver=(Get-FileHash -LiteralPath $PSCommandPath).Hash
$isEditor = [IO.Path]::GetFileName($Executable) -like 'UnrealEditor*'
if ($isEditor -and !$Project) { $Project = Join-Path $projectRoot 'UE5_RogueliteDemo.uproject' }
$output = Join-Path (Join-Path $projectRoot 'Saved') $ReportName
New-Item -ItemType Directory -Force -Path $output | Out-Null
$results = [Collections.Generic.List[object]]::new()
$distances = [Collections.Generic.List[object]]::new()
foreach ($rate in ($Fps | Select-Object -Unique)) {
    if ($rate -lt 15 -or $rate -gt 240) { throw "Invalid frame rate: $rate" }
    $name = "SwordDash-$rate"
    $log = Join-Path $output "$name.log"
    $profile=Join-Path $output "$name-User"
    if ((Test-Path -LiteralPath $log) -or (Test-Path -LiteralPath $profile)) { throw "Existing evidence at $output. Choose another ReportName." }
    $arguments = @()
    if ($isEditor) { $arguments += @("`"$Project`"", '-game') }
    $execCommands = "t.MaxFPS $rate"
    if ($ConsoleCommands) { $execCommands += ",$ConsoleCommands" }
    $arguments += @('-unattended', '-nosplash', '-nosound', '-manualmotionverify', "-motionfps=$rate", "-ExecCmds=`"$execCommands`"", "-abslog=`"$log`"")
    $arguments += ('-UserDir="'+$profile+'"')
    if ($Rendered) { $arguments += @('-RenderOffScreen', '-windowed', '-ForceRes', '-ResX=1280', '-ResY=720') } else { $arguments += '-nullrhi' }
    if ($Capture) { $arguments += @('-capture', "-capturefolder=`"$(Join-Path $output "$name-Frames")`"") }
    $arguments += $ExtraArguments
    $process = Start-Process -FilePath $Executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $started = Get-Date
    $timedOut = $false
    while (!$process.HasExited) {
        if (((Get-Date) - $started).TotalSeconds -gt 100) { $timedOut = $true; $process.Kill(); break }
        Start-Sleep -Milliseconds 500
        $process.Refresh()
    }
    $process.WaitForExit()
    $content = if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw } else { '' }
    $complete = $content -match 'MOTION_V3 COMPLETE failures=0'
    $failure = $content -match 'MOTION_V3 FAIL|Fatal error:|Assertion failed:|Handled ensure'
    $passed = !$timedOut -and $process.ExitCode -eq 0 -and $complete -and !$failure -and $content -match 'LogExit: Exiting\.'
    $results.Add([pscustomobject]@{ Name=$name; RequestedFPS=$rate; Passed=$passed; ExitCode=$process.ExitCode; TimedOut=$timedOut; Seconds=[math]::Round(((Get-Date)-$started).TotalSeconds,2); Log=$log })
    $pattern = 'MOTION_V3 DISTANCE name=(\S+) requested_fps=(\d+) measured_fps=([\d.]+) horizontal_cm=([\d.]+) expected_cm=([\d.]+) vertical_cm=([-\d.]+) frames=(\d+)'
    foreach ($match in [regex]::Matches($content, $pattern)) {
        $distances.Add([pscustomobject]@{ Case=$match.Groups[1].Value; RequestedFPS=[int]$match.Groups[2].Value; MeasuredFPS=[double]$match.Groups[3].Value; HorizontalCM=[double]$match.Groups[4].Value; ExpectedCM=[double]$match.Groups[5].Value; VerticalCM=[double]$match.Groups[6].Value; Frames=[int]$match.Groups[7].Value })
    }
    $results | Export-Csv -LiteralPath (Join-Path $output 'Results.csv') -NoTypeInformation -Encoding utf8
    $distances | Export-Csv -LiteralPath (Join-Path $output 'Distances.csv') -NoTypeInformation -Encoding utf8
    Write-Host "${name}: $passed (exit $($process.ExitCode))"
}
$freeDistances = @($distances | Where-Object Case -ne 'ground_wall')
$spread = if ($freeDistances.Count) { ($freeDistances.HorizontalCM | Measure-Object -Maximum).Maximum - ($freeDistances.HorizontalCM | Measure-Object -Minimum).Minimum } else { [double]::PositiveInfinity }
$coverage = $distances.Count -eq ($results.Count * 9)
$summary = [ordered]@{ Runs=$results.Count; Failures=@($results | Where-Object { !$_.Passed }).Count; CompleteCaseCoverage=$coverage; UnblockedDistanceSpreadCM=$spread; FrameRates=@($results.RequestedFPS) }
$summary['Passed']=($summary.Runs -gt 0 -and !$summary.Failures -and $coverage -and $spread -le 3)
$summary['SHA256']=$sha
$summary['ScriptSHA256']=$driver
$summary['Executable']=$Executable
if ($isEditor) { $summary['ModuleSHA256']=(Get-FileHash -LiteralPath (Join-Path $projectRoot 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
$summary | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $output 'Summary.json') -Encoding utf8
Write-Host ($summary | ConvertTo-Json -Compress)
if (!$summary.Passed) { exit 1 }
exit 0
