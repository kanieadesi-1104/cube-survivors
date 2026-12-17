[CmdletBinding()]
param(
    [string]$Executable,
    [string]$EditorProject,
    [ValidateSet('normal','elite','final','stress')][string[]]$Scene = @('normal','elite','final','stress'),
    [ValidateRange(3,300)][int]$Seconds = 15,
    [ValidateRange(1,45)][int]$Warmup = 4,
    [int]$Seed = 441,
    [ValidateRange(-1,15)][int]$Adapter = -1,
    [switch]$Capture,
    [string]$Report
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Executable) {
    $Executable = Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo.exe'
}
$Executable = (Get-Item -LiteralPath $Executable -ErrorAction Stop).FullName
if ($Executable -match '-Shipping\.exe$') { throw 'Pressure capture requires a Development build.' }
if ($EditorProject) {
    $EditorProject = (Get-Item -LiteralPath $EditorProject -ErrorAction Stop).FullName
}
if (!$Report) { $Report = 'Pressure-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID" }
if ($Report -notmatch '^[a-zA-Z0-9_-]+$') { throw 'Report must be a new identifier in Saved/Validation.' }
$folder = Join-Path $root "Saved/Validation/$Report"
if (Test-Path -LiteralPath $folder) { throw "Report already exists: $folder" }
New-Item -ItemType Directory -Path $folder -Force | Out-Null
Write-Host "Rendered pressure audit -> $folder"

function Read-PressureFields([string]$Line) {
    $result = [ordered]@{}
    foreach ($pair in [regex]::Matches($Line, '(?<k>\w+)=(?:"(?<v>[^"]*)"|(?<v>\S+))')) {
        $key = $pair.Groups['k'].Value
        $value = $pair.Groups['v'].Value
        if ($value -match '^-?\d+$') { $result[$key] = [long]$value }
        elseif ($value -match '^-?\d+\.\d+$') {
            $result[$key] = [double]::Parse($value, [Globalization.CultureInfo]::InvariantCulture)
        } else { $result[$key] = $value }
    }
    return $result
}

$hardware = [ordered]@{}
try {
    $hardware.CPU = @(Get-CimInstance Win32_Processor | Select-Object Name,NumberOfCores,NumberOfLogicalProcessors)
    $hardware.RAMBytes = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
    $hardware.GraphicsAdapters = @(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion)
    $hardware.OS = Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber
} catch { $hardware.Diagnostic = $_.Exception.Message }

$reportData = [ordered]@{
    Executable=$Executable
    SHA256=(Get-FileHash -LiteralPath $Executable -Algorithm SHA256).Hash
    EditorProject=$EditorProject
    Hardware=$hardware
    Seed=$Seed
    WarmupSeconds=$Warmup
    SampleSeconds=$Seconds
    Scope='Development, D3D12, offscreen 1920x1080, 100% scale, no frame cap. Captured indicates valid execution. FPS and percentiles describe this device only.'
    Scripted='Rooms use generated geometry, actual deployments, combat, camera, HUD and AI. An injected gunner enters the room and recovers health continuously. Final samples the opening core phase.'
    Stress='Synthetic wave, inflated enemy HP, sustained 72 enemy and 8 gunner control rounds plus organic attacks. Three primed circuit reactions every 110 ms. CSV enemy_rounds excludes organic attacks for this scene.'
    Timing='Real tick intervals, nearest-rank percentiles. Thread, GPU and memory counters are latest available RHI snapshots and may lag wall time. Zero or missing counters are excluded per metric. Local memory is process VRAM in MiB.'
    Scenes=@()
}
$summary = Join-Path $folder 'Summary.json'
foreach ($item in ($Scene | Select-Object -Unique)) {
    $name = $item.ToLowerInvariant()
    $log = Join-Path $folder "$name.log"
    $csv = Join-Path $folder "$name.csv"
    $profile = Join-Path $folder "$name-User"
    $arguments = @()
    if ($EditorProject) { $arguments += @(('"' + $EditorProject + '"'),'-game') }
    $arguments += @(
        '-pressureaudit', "-pressurescene=$name", "-pressureseconds=$Seconds", "-pressurewarmup=$Warmup",
        ('-pressureout="' + $csv + '"'), ('-abslog="' + $log + '"'), ('-UserDir="' + $profile + '"'),
        "-seed=$Seed", '-nosplash', '-unattended', '-NoVSync', '-d3d12', '-gpupreference=2',
        '-RenderOffScreen', '-windowed', '-ForceRes', '-ResX=1920', '-ResY=1080'
    )
    if ($Adapter -ge 0) { $arguments += "-graphicsadapter=$Adapter" }
    if ($Capture) { $arguments += '-pressurecapture' }
    Write-Host "Capturing $name"
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $process = Start-Process -FilePath $Executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $timedOut = !$process.WaitForExit(($Seconds + $Warmup + 210) * 1000)
    if ($timedOut -and !$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $watch.Stop()
    $lines = @()
    if (Test-Path -LiteralPath $log) { $lines = @(Get-Content -LiteralPath $log -Encoding utf8) }
    $problems = @($lines | Where-Object { $_ -match 'Fatal error:|Assertion failed:|Handled ensure|Unhandled Exception:|GPU crashed|Out of video memory' })
    $metrics = [ordered]@{}
    $markers = [ordered]@{}
    foreach ($line in $lines) {
        if ($line -notmatch 'PRESSURE_AUDIT (START|READY|CAPTURE|STAT|COMPLETE) ') { continue }
        $marker = $Matches[1]
        $values = Read-PressureFields $line
        if ($marker -eq 'STAT') { $metrics[$values.metric] = $values }
        else { $markers[$marker] = $values }
    }
    $frames = 0
    if (Test-Path -LiteralPath $csv) { $frames = [Math]::Max(0, [IO.File]::ReadAllLines($csv).Length - 1) }
    $result = $markers.COMPLETE
    $captured = !$timedOut -and $process.ExitCode -eq 0 -and !$problems.Count -and $result.status -eq 'captured' -and
        $result.scene -eq $name -and $frames -ge 30 -and $frames -eq $result.frames -and $metrics.wall_ms.valid -eq $frames -and
        $markers.CAPTURE.width -eq 1920 -and $markers.CAPTURE.height -eq 1080
    if ($name -eq 'stress') { $captured = $captured -and $result.full_pressure -eq $frames }
    $images = @(Get-ChildItem -LiteralPath $folder -Filter "$name.*.png" -File | Select-Object -ExpandProperty FullName)
    if ($Capture -and $images.Count -ne 3) { Write-Warning "Incomplete image sequence for $name" }
    $entry = [ordered]@{
        Scene=$name
        Captured=[bool]$captured
        HardwareCountersComplete=($captured -and $result.gpu_valid -ge .9*$frames -and $result.memory_valid -ge .9*$frames)
        FrameCount=$frames
        TimedOut=$timedOut
        ExitCode=$process.ExitCode
        ProcessSeconds=[Math]::Round($watch.Elapsed.TotalSeconds,2)
        Diagnostics=$problems
        Markers=$markers
        Metrics=$metrics
        Log=$log
        CSV=$csv
        WarmupImages=$images
    }
    $reportData.Scenes += $entry
    $reportData | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath $summary -Encoding utf8
    Write-Host ("{0} captured={1} frames={2} fps={3} p95_ms={4} telemetry={5}" -f $name, $captured, $frames, $result.fps, $metrics.wall_ms.p95, $entry.HardwareCountersComplete)
}
Write-Output $summary
if (@($reportData.Scenes | Where-Object { !$_.Captured }).Count) { throw "Some captures failed. See $summary" }
if (@($reportData.Scenes | Where-Object { !$_.HardwareCountersComplete }).Count) {
    Write-Warning 'GPU or process VRAM counters were incomplete. Do not infer a hardware pass from capture status.'
}
