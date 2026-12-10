param(
    [string]$Executable,
    [string]$EditorProject,
    [ValidateSet('Campaign','Input','Weapons','Enemies','Routes')][string]$Suite = 'Campaign',
    [int]$Seed = 441,
    [switch]$Gunner,
    [switch]$Fallback,
    [switch]$FullInput,
    [switch]$KnifeFixture,
    [ValidateRange(0,4)][int]$Route = 0,
    [switch]$RankB,
    [switch]$BossOnly,
    [switch]$Paid,
    [switch]$RoomMedia,
    [switch]$Baseline,
    [switch]$BodyRange,
    [switch]$MenuKeys,
    [switch]$RegionAudit,
    [switch]$Detour,
    [switch]$Rendered,
    [ValidateRange(0,240)][int]$Fps = 0,
    [string]$Report = 'CampaignV3',
    [ValidateSet('Legacy','A','B')][string]$Profile,
    [switch]$Pressure,
    [switch]$DefensiveInput,
    [switch]$BalanceFixture,
    [switch]$FlightFurnace,
    [ValidateSet('Grunt','RuinsMite','Runner','Bulwark','Shooter','TideCaster','ForgeCharger','WindDiver','HoverArcher')][string]$CycleType,
    [switch]$RestartFixture,
    [switch]$FirstFloor
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable = Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo.exe' }
if (!(Test-Path -LiteralPath $Executable)) { throw "Missing executable $Executable" }
$out = Join-Path (Join-Path $root 'Saved') $Report
New-Item -ItemType Directory -Path $out -Force | Out-Null
$role = if ($Gunner) { 'Gunner' } else { 'Sword' }
$display = if ($Rendered) { 'Rendered' } else { 'Headless' }
if ($Route) { $Suite = 'Input'; $Gunner = $Route -ge 3; $role = @('','Sweep','Stab','Precision','Skirmish')[$Route] }
if ($FirstFloor) { $FullInput = $true }
if ($FullInput) { $Suite = 'Input' }
if ($KnifeFixture) {
    if ($Gunner -or $FullInput) {throw 'The starting knife fixture requires a single-room swordfighter input run.'}
    $Suite = 'Input'
    $role = 'Knife'
}
$name = "$Suite-$Seed-$role-$display"
if ($FullInput) { $name += '-Full' }
if ($BodyRange) { $name += '-BodyRange' }
if ($Baseline) { $name += '-NoEffect' }
if ($RankB) { $name += '-B' }
if ($BossOnly) { $name += '-BossOnly' }
if ($Paid) { $name += '-Paid' }
if ($Fallback) { $name += '-Fallback' }
if ($RegionAudit) { $name += '-Region' }
if ($Detour) {
    if (!$FullInput -or $BossOnly) {throw 'Detour requires a full input run which opens ordinary chests.'}
    $name += '-Detour'
}
if ($Fps) { $name += "-${Fps}fps" }
if ($Profile) { $name += "-v8$Profile" }
if ($CycleType) {
    if ($Suite -ne 'Enemies') { throw 'CycleType requires the Enemies suite.' }
    $name += "-Cycle-$CycleType"
}
if ($DefensiveInput) { $name += '-Defensive' }
if ($FirstFloor) { $name += '-FirstFloor' }
if ($RestartFixture) {
    if ($Suite -ne 'Input' -or $Profile -in @('A','Legacy')) { throw 'RestartFixture expects an Input run with the reference profile.' }
    $name += '-Restart'
}
if ($BalanceFixture) {
    if ($Suite -ne 'Enemies') { throw 'BalanceFixture requires the Enemies suite.' }
    $name += '-Balance'
}
if ($FlightFurnace) {
    if ($Suite -ne 'Enemies') { throw 'FlightFurnace requires the Enemies suite.' }
    $name += '-FlightFurnace'
}
$settings = @{
    Campaign = @{ Flag = '-campaignverify'; Marker = 'CAMPAIGN_V3'; Timeout = 275 }
    Input = @{ Flag = '-roominputverify'; Marker = 'ROOMINPUT_V3'; Timeout = 840 }
    Weapons = @{ Flag = '-weaponverify'; Marker = 'WEAPON_V3'; Timeout = 160 }
    Routes = @{ Flag = '-buildrewardverify'; Marker = 'ROUTE_V6'; Timeout = 150 }
    Enemies = @{ Flag = '-foeverify'; Marker = 'FOE_V3'; Timeout = 130 }
}[$Suite]
$log = Join-Path $out "$name.log"
$arguments = @()
if ($EditorProject) { $arguments += @("`"$EditorProject`"", '-game') }
$arguments += @($settings.Flag, "-seed=$Seed", '-nosplash', '-nosound', '-unattended', "-abslog=`"$log`"")
# Keep automated gameplay and onboarding preferences out of the user's playable profile.
$arguments += "-UserDir=`"$(Join-Path $out ($name+'-Profile'))`""
if ($Route) { $arguments += "-v6route=$Route" }
if ($Profile) { $arguments += "-v8profile=$Profile" }
if ($CycleType) { $arguments += "-v8cycle=$CycleType" }
if ($Pressure) { $arguments += '-v8telemetry' }
if ($RestartFixture) { $arguments += '-v8restart' }
if ($DefensiveInput) { $arguments += '-v8defense' }
if ($FirstFloor) { $arguments += '-v8firstfloor' }
if ($BalanceFixture) { $arguments += '-v8foechecks' }
if ($FlightFurnace) { $arguments += '-v8flightfurnace' }
if ($RegionAudit) {
    if ($Suite -ne 'Campaign') {throw 'RegionAudit runs with the Campaign suite.'}
    $arguments += '-v7audit'
}
if ($Detour) { $arguments += '-v7detour' }
if ($MenuKeys) { $arguments += '-v6menukeys' }
if ($BodyRange) { $arguments += '-v6bodyrange' }
if ($Baseline) { $arguments += '-v6baseline' }
if ($RankB) { $arguments += '-v6rankb' }
if ($BossOnly) { $arguments += '-v6bosses' }
if ($Paid) { $arguments += '-v6paid' }
if ($RoomMedia -and $Rendered) { $arguments += @('-v6capture','-UseFixedTimeStep',('-FPS=' + $(if ($Fps) { $Fps } else { 60 }))) }
if ($Gunner) { $arguments += '-gunner' }
if ($FullInput) { $arguments += '-fullinput' }
if ($KnifeFixture) { $arguments += '-startingknife' }
if ($Fps) { $arguments += "-ExecCmds=`"t.MaxFPS $Fps`"" }
if ($Fallback) { $arguments += '-fallbackmap' }
if ($Rendered) {
    $captures = Join-Path $out "$name-Images"
    $arguments += @('-RenderOffScreen','-windowed','-ResX=1280','-ResY=720',"-capturefolder=`"$captures`"")
} else { $arguments += '-nullrhi' }
$process = Start-Process -FilePath $Executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
$watch = [Diagnostics.Stopwatch]::StartNew()
$timeout = if ($DefensiveInput -and $FullInput) { 1540 } else { $settings.Timeout }
$timedOut = !$process.WaitForExit(1000 * $timeout)
if ($timedOut) { $process.Kill(); $process.WaitForExit() }
$content = if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw -Encoding UTF8 } else { '' }
$marker = $settings.Marker
$done = [regex]::Match($content, "(?m)$marker COMPLETE[^\r\n]*")
$failures = [regex]::Matches($content, "(?m)$marker FAIL[^\r\n]*|Fatal error:[^\r\n]*|Assertion failed:[^\r\n]*|Handled ensure[^\r\n]*")
$passed = !$timedOut -and $process.ExitCode -eq 0 -and $done.Success -and $done.Value -match 'failures=0\b' -and !$failures.Count
$result = [ordered]@{ Suite=$Suite; Seed=$Seed; Role=$role; FullInput=[bool]$FullInput; Rendered=[bool]$Rendered; ForcedFallback=[bool]$Fallback; Passed=$passed; Seconds=[math]::Round($watch.Elapsed.TotalSeconds,2); ExitCode=$process.ExitCode; TimedOut=$timedOut; Summary=$done.Value; Failures=@($failures | ForEach-Object Value); Log=$log }
if ($Detour) {
    $events = [regex]::Matches($content, 'V7_DETOUR [^\r\n]+')
    $sequence = @('start=', 'entered branch=', 'branch_looted ', 'traversed quiet_room=', 'rejoined main_room=')
    $confirmed = $events.Count -eq $sequence.Count -and $done.Value -match '\bchests=13\b' -and $done.Value -match '\bfloors_finished=3\b'
    for ($i=0; $confirmed -and $i -lt $sequence.Count; $i++) {
        $confirmed = $events[$i].Value.StartsWith('V7_DETOUR ' + $sequence[$i])
    }
    $result['DetourEvents'] = @($events | ForEach-Object Value)
    if (!$confirmed) { $passed=$false; $result.Passed=$false; $result.Failures += 'Missing detour sequence, three floors or 13 opened chests.' }
}
$measurement = [regex]::Match($content, 'ROOMINPUT_V4 METRICS weapon=(\d+) game_seconds=([\d.]+) shield_damage=([\d.]+) health_damage=([\d.]+) attacks=(\d+) kills=(\d+)')
if ($measurement.Success) {
    $v = $measurement.Groups
    $result['Encounter'] = [ordered]@{ Weapon=[int]$v[1].Value; GameSeconds=[double]$v[2].Value; ShieldDamage=[double]$v[3].Value; HealthDamage=[double]$v[4].Value; Attacks=[int]$v[5].Value; Kills=[int]$v[6].Value }
}
$result | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 -LiteralPath (Join-Path $out "$name.json")
$result | ConvertTo-Json -Depth 4
if (!$passed) { exit 1 }

