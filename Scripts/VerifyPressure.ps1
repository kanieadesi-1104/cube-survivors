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
    [switch]$Crossfire,
    [switch]$SustainRoster,
    [switch]$LowQuality,
    [Alias('PressurePalette')][ValidateRange(0,2)][int]$Palette,
    [Alias('PressureLowFlash')][switch]$LowFlash,
    [ValidateSet('Project','Epic','High','Medium','Low','AA','Cascade','NoGI','NoIndirect',
        'NoReflections','NoShadows','NoPostFX','Full','Balanced')]
    [string]$RenderProfile = 'Project',
    [string]$Report
)
$ErrorActionPreference = 'Stop'

# Fixed diagnostic presets only. Nothing supplied by the caller is interpolated
# into the engine console. Resolution, time and window checks remain independent.
function Get-PressureRenderPlan([string]$Name) {
    $levels = @{Low=0; Medium=1; High=2; Epic=3}
    $settings = [ordered]@{}
    if ($levels.ContainsKey($Name)) {
        foreach ($group in @('ViewDistance','AntiAliasing','Shadow','GlobalIllumination','Reflection',
                'PostProcess','Texture','Effects','Foliage','Shading','Landscape')) {
            $settings["sg.$($group)Quality"] = $levels[$Name]
        }
    } else {
        $settings = switch ($Name) {
            'Project'       { [ordered]@{} }
            'AA'            { [ordered]@{'r.AntiAliasingMethod'=2} }
            'Cascade'       { [ordered]@{'r.Shadow.Virtual.Enable'=0} }
            'NoGI'          { [ordered]@{'r.DynamicGlobalIlluminationMethod'=0; 'r.ReflectionMethod'=0} }
            'NoIndirect'    { [ordered]@{'r.DynamicGlobalIlluminationMethod'=0} }
            'NoReflections' { [ordered]@{'r.ReflectionMethod'=0} }
            'NoShadows'     { [ordered]@{'sg.ShadowQuality'=0} }
            'NoPostFX'      { [ordered]@{'sg.PostProcessQuality'=0} }
            'Balanced' {
                [ordered]@{'r.AntiAliasingMethod'=2; 'sg.GlobalIlluminationQuality'=1; 'sg.ReflectionQuality'=1
                    'sg.ShadowQuality'=2; 'sg.PostProcessQuality'=2; 'sg.EffectsQuality'=2}
            }
            'Full' {
                [ordered]@{'r.AntiAliasingMethod'=2; 'r.DynamicGlobalIlluminationMethod'=0; 'r.ReflectionMethod'=2
                    'r.Shadow.Virtual.Enable'=0; 'sg.ShadowQuality'=2; 'sg.PostProcessQuality'=2; 'sg.EffectsQuality'=2}
            }
            default { throw 'Unknown render preset.' }
        }
    }
    # Keep -pressurelow as the in-process scalability path for existing builds.
    $commands = if ($Name -ne 'Low' -and $settings.Count) {
        ($settings.GetEnumerator() | ForEach-Object { "$($_.Key) $($_.Value)" }) -join ','
    } else { '' }
    return [ordered]@{Name=$Name; Requested=$settings; ExecCmds=$commands}
}

function Test-PressureRenderPlan($Plan,$Markers) {
    $applied = $Markers.SETTINGS
    $differences = @()
    if ($null -ne $applied -and $applied.scene -ne $Markers.CAPTURE.scene) {
        $differences += 'Scene mismatch in renderer settings.'
    }
    if ($null -eq $applied -and $Plan.Name -eq 'Low') {
        # Older executables logged three group values in CAPTURE only.
        foreach ($group in @('quality','shadow','effects')) {
            if ($null -eq $Markers.CAPTURE -or $Markers.CAPTURE[$group] -ne 0) { $differences += "$group expected 0" }
        }
    } else {
        foreach ($option in $Plan.Requested.GetEnumerator()) {
            $key = $option.Key.Replace('.','_')
            if ($null -eq $applied -or !$applied.Contains($key)) {
                $differences += "$($option.Key) not measured"
            } elseif ($applied[$key] -ne $option.Value) {
                $differences += "$($option.Key) expected $($option.Value), measured $($applied[$key])"
            }
        }
    }
    if ($null -ne $Plan.Signals) {
        foreach ($signal in $Plan.Signals.GetEnumerator()) {
            if ($null -eq $applied -or !$applied.Contains($signal.Key)) {
                $differences += "$($signal.Key) not measured"
            } elseif ($applied[$signal.Key] -ne $signal.Value) {
                $differences += "$($signal.Key) expected $($signal.Value), measured $($applied[$signal.Key])"
            }
        }
    }
    return [ordered]@{
        Valid=($differences.Count -eq 0)
        Coverage=if ($null -eq $applied) { 'LegacyCapture' } else { 'EffectiveCVars' }
        Differences=$differences
    }
}

if ($LowQuality) {
    if ($RenderProfile -notin 'Low','Project') { throw '-LowQuality conflicts with the selected render preset.' }
    $RenderProfile = 'Low'
}
if ($SustainRoster -and ($Scene -contains 'stress' -or $Scene -contains 'final' -or $Crossfire)) {
    throw 'SustainRoster requires normal and/or elite. Natural samples do not use this option.'
}
$renderPlan = Get-PressureRenderPlan $RenderProfile
$renderPlan['Signals'] = [ordered]@{}
if ($PSBoundParameters.ContainsKey('Palette')) { $renderPlan.Signals['palette'] = $Palette }
if ($LowFlash) { $renderPlan.Signals['lowflash'] = 1 }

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

function Read-PressureTelemetry([string[]]$Lines) {
    $metrics = [ordered]@{}
    $markers = [ordered]@{}
    $windows = [ordered]@{}
    $images = @()
    $period = $false
    $wave = $null
    $gates = [ordered]@{}
    $starts = 0
    $releases = 0
    $minSpacing = $null
    $badSpacing = 0
    $badBudget = 0
    $smuRequests = 0
    $missingUsage = @()
    foreach ($line in $Lines) {
        if ($line -match 'LogMaterial: Had to pass SMU back to game thread') {
            ++$smuRequests
        } elseif ($line -match 'LogMaterial: Warning: Material .* missing usage flag ') {
            $missingUsage += ($line -split 'LogMaterial: Warning: ',2)[-1]
        }
        if ($line -match 'PRESSURE_AUDIT (START|READY|CAPTURE|SETTINGS|IMAGE|WINDOW|STAT|EFFECT_POOL|RING_POOL|FLIGHT|ROSTER|COMPLETE) ') {
            $marker = $Matches[1]
            $values = Read-PressureFields $line
            switch ($marker) {
                'IMAGE'  { $images += $values }
                'STAT'   { $metrics[$values.metric] = $values }
                'WINDOW' { $windows[$values.side] = $values }
                default  { $markers[$marker] = $values }
            }
            if ($marker -eq 'CAPTURE') { $period = $true }
            if ($marker -eq 'COMPLETE') { $period = $false }
            continue
        }
        if (!$period) { continue }
        if ($line -match 'V8_PRESSURE event=end .*reason=Audit ') {
            $wave = Read-PressureFields $line
        } elseif ($line -match 'V8_ATTACK event=(start|release) ') {
            $event = Read-PressureFields $line
            if ($event.event -eq 'start') {
                ++$starts
                if ($event.budget -gt $event.limit) { ++$badBudget }
            } else {
                ++$releases
                if ($event.spacing -ge 0) {
                    if ($null -eq $minSpacing -or $event.spacing -lt $minSpacing) { $minSpacing = $event.spacing }
                    if ($event.spacing -lt .18) { ++$badSpacing }
                }
            }
        } elseif ($line -match 'V8_GATE floor=') {
            $gate = Read-PressureFields $line
            $gates[$gate.reason] = [Math]::Round([double]$gates[$gate.reason] + $gate.seconds,3)
        }
    }
    $valid = $null -ne $wave -and $wave.profile -eq 'B' -and $wave.role -eq 1 -and
        $wave.seed -eq $markers.READY.seed -and $wave.combat -gt 0 -and $wave.room -eq $markers.READY.room -and
        $wave.floor -eq $markers.READY.floor -and $wave.wave -eq $markers.READY.wave -and
        $wave.starts -eq $starts -and $wave.releases -eq $releases -and $releases -gt 0 -and
        !$badSpacing -and !$badBudget -and !$markers.COMPLETE.over_budget
    $trend = $null
    if ($windows.begin -and $windows.end) {
        $trend = [ordered]@{
            P95DeltaMs = [Math]::Round($windows.end.p95_ms - $windows.begin.p95_ms,3)
            ActorDelta = [Math]::Round($windows.end.actors - $windows.begin.actors,1)
            LiveActorDelta = if ($windows.begin.actor_samples -gt 0 -and $windows.end.actor_samples -gt 0) {
                [Math]::Round($windows.end.live - $windows.begin.live,1)
            } else { $null }
            StaleSlotDelta = if ($windows.begin.actor_samples -gt 0 -and $windows.end.actor_samples -gt 0) {
                [Math]::Round($windows.end.stale - $windows.begin.stale,1)
            } else { $null }
            EffectDelta = if ($windows.begin.actor_samples -gt 0 -and $windows.end.actor_samples -gt 0) {
                [Math]::Round($windows.end.effects - $windows.begin.effects,1)
            } else { $null }
            IdleEffectDelta = if ($windows.begin.actor_samples -gt 0 -and $windows.end.actor_samples -gt 0 -and
                $windows.begin.Contains('idle_effects') -and $windows.end.Contains('idle_effects')) {
                [Math]::Round($windows.end.idle_effects - $windows.begin.idle_effects,1)
            } else { $null }
            BoltDelta = if ($windows.begin.actor_samples -gt 0 -and $windows.end.actor_samples -gt 0) {
                [Math]::Round($windows.end.bolts - $windows.begin.bolts,1)
            } else { $null }
            WorkingSetDeltaMiB = [Math]::Round($windows.end.working_mib - $windows.begin.working_mib,1)
            LocalDeltaMiB = if ($windows.begin.local_mib -gt 0 -and $windows.end.local_mib -gt 0) {
                [Math]::Round($windows.end.local_mib - $windows.begin.local_mib,1)
            } else { $null }
        }
    }
    $pool = $null
    if ($markers.Contains('EFFECT_POOL')) {
        $sample = $markers.EFFECT_POOL
        $consistent = $sample.scene -eq $markers.CAPTURE.scene
        foreach ($key in 'traces','trace_reuse','impacts','impact_reuse','peak_idle') {
            if (!$sample.Contains($key) -or $sample[$key] -isnot [long] -or $sample[$key] -lt 0) { $consistent = $false }
        }
        $consistent = $consistent -and $sample.traces -ge $sample.trace_reuse -and $sample.impacts -ge $sample.impact_reuse
        $pool = [ordered]@{
            Valid=[bool]$consistent
            Traces=$sample.traces
            TraceReuses=$sample.trace_reuse
            TraceMisses=if ($consistent) { $sample.traces - $sample.trace_reuse } else { $null }
            TraceReusePercent=if ($consistent -and $sample.traces) {
                [Math]::Round(100.0*$sample.trace_reuse/$sample.traces,2)
            } else { $null }
            Impacts=$sample.impacts
            ImpactReuses=$sample.impact_reuse
            ImpactMisses=if ($consistent) { $sample.impacts - $sample.impact_reuse } else { $null }
            ImpactReusePercent=if ($consistent -and $sample.impacts) {
                [Math]::Round(100.0*$sample.impact_reuse/$sample.impacts,2)
            } else { $null }
            PeakIdle=$sample.peak_idle
        }
    }
    if ($null -ne $pool -and $markers.Contains('RING_POOL')) {
        $rings = $markers.RING_POOL
        $consistent = $rings.scene -eq $markers.CAPTURE.scene
        foreach ($key in 'rings','reused','same_radius') {
            if (!$rings.Contains($key) -or $rings[$key] -isnot [long] -or $rings[$key] -lt 0) { $consistent = $false }
        }
        $consistent = $consistent -and $rings.rings -ge $rings.reused -and $rings.reused -ge $rings.same_radius
        $pool.Valid = $pool.Valid -and $consistent
        $pool.Rings = $rings.rings
        $pool.RingReuses = $rings.reused
        $pool.RingSameRadius = $rings.same_radius
        $pool.RingReusePercent = if ($consistent -and $rings.rings) {
            [Math]::Round(100.0*$rings.reused/$rings.rings,2)
        } else { $null }
    }
    return [ordered]@{
        Markers=$markers
        Metrics=$metrics
        EffectPool=$pool
        Windows=$windows
        Trend=$trend
        Images=$images
        MaterialUsage=[ordered]@{
            Clean=(!$smuRequests -and !$missingUsage.Count)
            GameThreadRequests=$smuRequests
            MissingUsage=@($missingUsage | Select-Object -Unique)
        }
        Scheduling=[ordered]@{
            Valid=[bool]$valid
            Room=$wave
            GatesInEnemySeconds=$gates
            MeasuredStarts=$starts
            MeasuredReleases=$releases
            MinimumSpacingSeconds=$minSpacing
            SpacingViolations=$badSpacing
            BudgetViolations=$badBudget
        }
    }
}

function Test-PressureImage([string]$Path) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf)) { return $false }
    $header = New-Object byte[] 24
    $stream = [IO.File]::OpenRead($Path)
    try {
        if ($stream.Read($header,0,24) -ne 24 -or $stream.Length -lt 256) { return $false }
    } finally { $stream.Dispose() }
    # PNG signature, IHDR and big-endian width/height. Visibility is a separate review.
    return [BitConverter]::ToString($header) -eq '89-50-4E-47-0D-0A-1A-0A-00-00-00-0D-49-48-44-52-00-00-07-80-00-00-04-38'
}

$hardware = [ordered]@{}
try {
    $hardware.CPU = @(Get-CimInstance Win32_Processor | Select-Object Name,NumberOfCores,NumberOfLogicalProcessors)
    $hardware.RAMBytes = (Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory
    $hardware.GraphicsAdapters = @(Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion)
    $hardware.OS = Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber
} catch { $hardware.Diagnostic = $_.Exception.Message }

$projectModule = if ($EditorProject) {
    Join-Path (Split-Path -Parent $EditorProject) 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll'
} else { $Executable }
$reportData = [ordered]@{
    Executable=$Executable
    SHA256=(Get-FileHash -LiteralPath $Executable -Algorithm SHA256).Hash
    EditorProject=$EditorProject
    Module=$projectModule
    ModuleSHA256=if (Test-Path -LiteralPath $projectModule -PathType Leaf) {
        (Get-FileHash -LiteralPath $projectModule -Algorithm SHA256).Hash
    } else { $null }
    ScriptSHA256=(Get-FileHash -LiteralPath $PSCommandPath -Algorithm SHA256).Hash
    Hardware=$hardware
    Seed=$Seed
    Quality=$RenderProfile
    RenderPlan=$renderPlan
    ImagesRequested=[bool]$Capture
    WarmupSeconds=$Warmup
    SampleSeconds=$Seconds
    Scope='Development, D3D12, offscreen 1920x1080, 100% scale, no frame cap. Captured indicates valid execution. FPS and percentiles describe this device only.'
    Scripted='Rooms use generated geometry, actual deployments, combat, camera, HUD and AI. An injected gunner enters the room and recovers health continuously. Final samples the opening core phase.'
    Stress='Synthetic wave, inflated enemy HP, sustained 72 enemy and 8 gunner control rounds plus organic attacks. Three primed circuit reactions every 110 ms. CSV enemy_rounds excludes organic attacks for this scene.'
    Timing='Real tick intervals, nearest-rank percentiles. Thread, GPU and memory counters are latest available RHI snapshots and may lag wall time. Zero or missing counters are excluded per metric. Local memory is process VRAM in MiB.'
    Scheduling='Only grants and releases after CAPTURE, including attacks queued during warmup. Wait times use game seconds. Gate totals sum across enemies. The synthetic pool is excluded from authored attack points, but participates in damage and reachable projectile checks.'
    Trend='Time-matched first and last quarters capped at 20s each. UE GetActorCount includes level actor array slots awaiting collection. Growth alone does not prove a leak. Working set is polled twice a second. Screenshots only precede timing.'
    Actors='ActorDelta counts all level array slots. When present, live and stale entries, effects and hostile projectiles are sampled every 0.5s. The latter four CSV fields use -1 for unsampled frames. Null trends indicate no paired counts.'
    Images='Three pre-timing viewport captures, at least 540 ms apart. Projected centres and static cover rays are logged with each image. edge_samples, edge_screen and edge_clear count physical danger rail samples, projected ones and those with clear static terrain rays. Counts are diagnostic, not pixel visibility. Image completeness checks PNG count, size and any requested palette or low-flash telemetry. Judge readability from the frames.'
    EffectPool='Tracer and impact requests after warmup. Misses count requests without a reusable actor. A null pool means the build has no counters. A null percentage means no requests or invalid counters.'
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
        '-pressureaudit', '-v8telemetry', "-pressurescene=$name", "-pressureseconds=$Seconds", "-pressurewarmup=$Warmup",
        ('-pressureout="' + $csv + '"'), ('-abslog="' + $log + '"'), ('-UserDir="' + $profile + '"'),
        "-seed=$Seed", '-nosplash', '-unattended', '-NoVSync', '-d3d12', '-gpupreference=2',
        '-RenderOffScreen', '-windowed', '-ForceRes', '-ResX=1920', '-ResY=1080'
    )
    if ($Adapter -ge 0) { $arguments += "-graphicsadapter=$Adapter" }
    if ($Capture) { $arguments += '-pressurecapture' }
    if ($Crossfire -and $name -eq 'stress') { $arguments += '-pressurecrossfire' }
    if ($SustainRoster) { $arguments += '-pressuresustain' }
    if ($renderPlan.Signals.Contains('palette')) { $arguments += "-pressurepalette=$Palette" }
    if ($LowFlash) { $arguments += '-pressurelowflash' }
    if ($RenderProfile -eq 'Low') { $arguments += '-pressurelow' }
    if ($renderPlan.ExecCmds) { $arguments += ('-ExecCmds="' + $renderPlan.ExecCmds + '"') }
    Write-Host "Capturing $name with $RenderProfile"
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $process = Start-Process -FilePath $Executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $timedOut = !$process.WaitForExit(($Seconds + $Warmup + 210) * 1000)
    if ($timedOut -and !$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    $watch.Stop()
    $lines = @()
    if (Test-Path -LiteralPath $log) { $lines = @(Get-Content -LiteralPath $log -Encoding utf8) }
    $problems = @($lines | Where-Object { $_ -match 'Fatal error:|Assertion failed:|Handled ensure|Unhandled Exception:|GPU crashed|Out of video memory' })
    $telemetry = Read-PressureTelemetry $lines
    $metrics = $telemetry.Metrics
    $markers = $telemetry.Markers
    $frames = 0
    if (Test-Path -LiteralPath $csv) { $frames = [Math]::Max(0, [IO.File]::ReadAllLines($csv).Length - 1) }
    $result = $markers.COMPLETE
    $ready = $markers.READY
    $roomMatches = $ready.scene -eq $name -and $ready.alive -gt 0 -and $markers.START.scene -eq $name -and
        $markers.CAPTURE.scene -eq $name
    $roster = switch ($name) {
        'normal' { $ready.floor -eq 3 -and $ready.room -eq 3 -and $ready.wave -eq 1 -and $ready.elites -eq 0 -and $ready.phase -eq 0 }
        'elite'  { $ready.floor -eq 3 -and $ready.room -eq 6 -and $ready.wave -eq 3 -and $ready.elites -gt 0 }
        'final'  { $ready.floor -eq 4 -and $ready.room -eq 0 -and $ready.phase -eq 1 }
        'stress' { $ready.floor -eq 3 -and $ready.room -eq 3 -and $ready.alive -eq 12 -and $ready.flying -eq 2 }
    }
    $kind = if ($name -eq 'stress') { 'injected' } elseif ($SustainRoster) { 'sustained-room' } else { 'scripted-room' }
    $representative = $roomMatches -and $roster -and $markers.START.kind -eq $kind
    if ($SustainRoster) {
        $representative = $representative -and $markers.ROSTER.scene -eq $name -and
            $markers.ROSTER.original -eq $ready.alive -and $markers.ROSTER.held_frames -eq $frames
    }
    $captured = !$timedOut -and $process.ExitCode -eq 0 -and !$problems.Count -and $result.status -eq 'captured' -and
        $representative -and $result.scene -eq $name -and $frames -ge 30 -and $frames -eq $result.frames -and $metrics.wall_ms.valid -eq $frames -and
        $markers.CAPTURE.width -eq 1920 -and $markers.CAPTURE.height -eq 1080 -and
        $markers.CAPTURE.screen -eq 100 -and $markers.CAPTURE.dynamic -eq 0 -and $markers.CAPTURE.maxfps -eq 0 -and
        $markers.CAPTURE.vsync -eq 0 -and $markers.START.offscreen -eq 1 -and $markers.START.rhi -eq 'D3D12' -and
        $result.elapsed -ge $Seconds -and $markers.READY.seed -eq $Seed -and $telemetry.Scheduling.Valid
    $renderCheck = Test-PressureRenderPlan $renderPlan $markers
    if (!$renderCheck.Valid) { Write-Warning ($renderCheck.Differences -join ', ') }
    $captured = $captured -and $renderCheck.Valid
    $flight = $null
    if ($name -eq 'stress') {
        $captured = $captured -and $result.full_pressure -eq $frames
        $sample = $markers.FLIGHT
        if ($null -ne $sample) {
            $ok = $sample.scene -eq 'stress' -and $sample.steps -eq 8*$frames -and $sample.steps -gt 0 -and
                $sample.crossfire -eq [int]$Crossfire.IsPresent -and $sample.distance_cm -ge 0
            foreach ($key in 'moving','ended','volleys','steps','crossfire') {
                if ($sample[$key] -isnot [long] -or $sample[$key] -lt 0 -or $sample[$key] -gt $sample.steps) { $ok=$false }
            }
            $ok = $ok -and 8*$sample.volleys -le $sample.moving
            $flight = [ordered]@{
                Valid=[bool]$ok
                Crossfire=$Crossfire.IsPresent
                Steps=$sample.steps
                MovingSteps=$sample.moving
                MovingPercent=if ($ok) { [Math]::Round(100.0*$sample.moving/$sample.steps,2) } else { $null }
                Ended=$sample.ended
                AllEightMovedFrames=$sample.volleys
                DistanceCm=$sample.distance_cm
            }
            Write-Host ("    movingSteps={0}/{1} allEightMoved={2}/{3}" -f $sample.moving,$sample.steps,$sample.volleys,$frames)
            $captured = $captured -and $ok
        }
        # The muzzle sample can legitimately impact at spawn. The companion
        # crossfire sample needs actual travel from all eight within a frame.
        if ($Crossfire) { $captured = $captured -and $flight.Valid -and $flight.AllEightMovedFrames -gt 0 }
    }
    $images = @(Get-ChildItem -LiteralPath $folder -Filter "$name.*.png" -File | Select-Object -ExpandProperty FullName)
    $imageComplete = $null
    if ($Capture) {
        $imageComplete = $images.Count -eq 3 -and $telemetry.Images.Count -eq 3 -and
            !@($images | Where-Object { !(Test-PressureImage $_) }).Count
        foreach ($signal in $renderPlan.Signals.GetEnumerator()) {
            foreach ($imageData in $telemetry.Images) {
                if (!$imageData.Contains($signal.Key) -or $imageData[$signal.Key] -ne $signal.Value) {
                    $imageComplete = $false
                    Write-Warning "$name image $($imageData.index) did not report requested $($signal.Key)=$($signal.Value)"
                }
            }
        }
        if (!$imageComplete) { Write-Warning "Incomplete or inconsistent 1080p PNG sequence for $name" }
        $captured = $captured -and $imageComplete
    }
    $entry = [ordered]@{
        Scene=$name
        Captured=[bool]$captured
        VerifiedRoster=[bool]$representative
        Sustained=[bool]$SustainRoster
        RenderCheck=$renderCheck
        MaterialUsage=$telemetry.MaterialUsage
        EffectPool=$telemetry.EffectPool
        FriendlyFlight=$flight
        HardwareCountersComplete=($captured -and $result.gpu_valid -ge .9*$frames -and $result.memory_valid -ge .9*$frames)
        FrameCount=$frames
        TimedOut=$timedOut
        ExitCode=$process.ExitCode
        ProcessSeconds=[Math]::Round($watch.Elapsed.TotalSeconds,2)
        Diagnostics=$problems
        Scheduling=$telemetry.Scheduling
        Windows=$telemetry.Windows
        ChangeDuringSample=$telemetry.Trend
        ImagesComplete=$imageComplete
        ImageContents=$telemetry.Images
        UncoveredWarningFrames=@($telemetry.Images | Where-Object { $_.warnings_screen -gt $_.warnings_covered }).Count
        UncoveredDangerEdgeFrames=@($telemetry.Images | Where-Object { $_.edge_clear -gt 0 }).Count
        FlyerInViewFrames=@($telemetry.Images | Where-Object { $_.flying_screen -gt 0 }).Count
        Mean60FPS=($captured -and $result.fps -ge 60)
        P95UnderFrameBudget=($captured -and $metrics.wall_ms.p95 -le (1000.0/60.0))
        Markers=$markers
        Metrics=$metrics
        Log=$log
        CSV=$csv
        WarmupImages=$images
    }
    if ($null -ne $entry.EffectPool) {
        $pool = $entry.EffectPool
        if ($pool.Contains('Rings')) {
            Write-Host ("    ringsReused={0}/{1} sameRadius={2}" -f $pool.RingReuses, $pool.Rings, $pool.RingSameRadius)
        }
        if (!$pool.Valid) { Write-Warning "Inconsistent transient effect counters for $name." }
        else {
            Write-Host ("    tracersReused={0}/{1} impactsReused={2}/{3} peakIdle={4}" -f $pool.TraceReuses, $pool.Traces, $pool.ImpactReuses, $pool.Impacts, $pool.PeakIdle)
        }
    }
    if (!$entry.MaterialUsage.Clean) {
        Write-Warning "Material usage diagnostics during $name. Review the fallback and game thread requests in Summary.json."
    }
    if ($Capture -and $imageComplete -and !$entry.UncoveredWarningFrames) {
        Write-Warning "No unobstructed warning centre projected in $name. Review the HUD and camera before using the sequence."
    }
    if ($Capture -and $name -eq 'stress' -and $imageComplete -and !$entry.FlyerInViewFrames) {
        Write-Warning 'The pressure sequence does not include a projected flying actor centre. Review a second seed for silhouette coverage.'
    }
    $reportData.Scenes += $entry
    $reportData | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath $summary -Encoding utf8
    Write-Host ("{0} captured={1} frames={2} fps={3} p95_ms={4} telemetry={5}" -f $name, $captured, $frames, $result.fps, $metrics.wall_ms.p95, $entry.HardwareCountersComplete)
    $record = $entry.Scheduling.Room
    Write-Host ("    starts={0} releases={1} waitP95={2} waitMax={3} gapRatio={4} peakPoints={5} spacing={6}" -f $record.starts, $record.releases, $record.waitP95, $record.waitMax, $record.gapRatio, $record.peakBudget, $entry.Scheduling.MinimumSpacingSeconds)
}
Write-Output $summary
if (@($reportData.Scenes | Where-Object { !$_.Captured }).Count) { throw "Some captures failed. See $summary" }
if (@($reportData.Scenes | Where-Object { !$_.HardwareCountersComplete }).Count) {
    Write-Warning 'GPU or process VRAM counters were incomplete. Do not infer a hardware pass from capture status.'
}
