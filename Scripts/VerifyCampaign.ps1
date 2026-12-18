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
    [switch]$EventAudit,
    [switch]$TerrainAudit,
    [switch]$StoryFrames,
    [switch]$WeaponPortraits,
    [switch]$Detour,
    [switch]$BranchInput,
    [switch]$PrecisionInput,
    [switch]$WeaponInput,
    [switch]$WeaponTactics,
    [switch]$Rendered,
    [ValidateRange(0,240)][int]$Fps = 0,
    [string]$Report = 'CampaignV3',
    [ValidateSet('Legacy','A','B')][string]$Profile,
    [switch]$Pressure,
    [switch]$DefensiveInput,
    [switch]$AbilityInput,
    [switch]$BalanceFixture,
    [switch]$FlightFurnace,
    [ValidateSet('Grunt','RuinsMite','Runner','Bulwark','Shooter','TideCaster','ForgeCharger','WindDiver','HoverArcher')][string]$CycleType,
    [switch]$RestartFixture,
    [switch]$FirstFloor,
    [switch]$JourneyInput,
    [switch]$PadInput
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable = Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo.exe' }
if (!(Test-Path -LiteralPath $Executable)) { throw "Missing executable $Executable" }
$out = Join-Path (Join-Path $root 'Saved') $Report
New-Item -ItemType Directory -Path $out -Force | Out-Null
$role = if ($Gunner) { 'Gunner' } else { 'Sword' }
$display = if ($Rendered) { 'Rendered' } else { 'Headless' }
if ($PadInput) { $JourneyInput = $true }
if ($WeaponInput -and !$JourneyInput) { throw 'WeaponInput requires JourneyInput or PadInput.' }
if ($WeaponTactics -and !$WeaponInput) { throw 'WeaponTactics requires WeaponInput.' }
if ($PrecisionInput -and (!$Gunner -or !$JourneyInput)) {
    throw 'PrecisionInput requires Gunner and JourneyInput or PadInput for the full campaign.'
}
if ($BranchInput -and (!$JourneyInput -or $Seed -ne 441)) {
    throw 'BranchInput exercises the seed 441 archive and service route with JourneyInput or PadInput.'
}
if ($JourneyInput) {
    if ($Route -or $FirstFloor -or $BossOnly -or $Baseline -or $BodyRange -or $Paid -or $RoomMedia -or
        $RestartFixture -or $KnifeFixture -or $RankB -or $Profile -in @('Legacy','A')) {
        throw 'JourneyInput and PadInput require a new full campaign on the reference combat settings.'
    }
    $FullInput = $AbilityInput = $DefensiveInput = $true
}
if ($Route) { $Suite = 'Input'; $Gunner = $Route -ge 3; $role = @('','Sweep','Stab','Precision','Skirmish')[$Route] }
if ($FirstFloor) { $FullInput = $true }
if ($FullInput) { $Suite = 'Input' }
if ($KnifeFixture) {
    if ($Gunner -or $FullInput) {throw 'The starting knife fixture requires a single-room swordfighter input run.'}
    $Suite = 'Input'
    $role = 'Knife'
}
$name = "$Suite-$Seed-$role-$display"
if ($TerrainAudit) {
    if ($Suite -ne 'Campaign' -or $StoryFrames -or $RegionAudit -or $EventAudit) {
        throw 'Run TerrainAudit on its own in the Campaign suite.'
    }
    $name += '-Terrain'
}
if ($StoryFrames) {
    if (!$RegionAudit -or $EventAudit -or $Suite -ne 'Campaign' -or !$Rendered) { throw 'Use StoryFrames with Campaign -RegionAudit -Rendered.' }
    $name += '-Stories'
}
if ($WeaponPortraits) {
    if ($Suite -ne 'Weapons' -or !$Rendered) { throw 'Use WeaponPortraits with Weapons -Rendered.' }
    $name += '-Portraits'
}
if ($FullInput) { $name += '-Full' }
if ($PadInput) { $name += '-PadInput' }
elseif ($JourneyInput) { $name += '-JourneyInput' }
if ($BranchInput) { $name += '-Branch' }
if ($PrecisionInput) { $name += '-Precision' }
if ($WeaponInput) { $name += '-Weapons' }
if ($WeaponTactics) { $name += '-Tactics' }
if ($AbilityInput) {
    if ($Suite -ne 'Input' -or !$FullInput -or $FirstFloor -or $BossOnly -or $RestartFixture -or $Route) {
        throw 'AbilityInput expects a full input campaign with ordinary combat, without a route, boss or restart fixture.'
    }
    $name += '-Abilities'
}
if ($MenuKeys) { $name += '-MenuKeys' }
if ($BodyRange) { $name += '-BodyRange' }
if ($Baseline) { $name += '-NoEffect' }
if ($RankB) { $name += '-B' }
if ($BossOnly) { $name += '-BossOnly' }
if ($Paid) { $name += '-Paid' }
if ($Fallback) { $name += '-Fallback' }
if ($RegionAudit) { $name += '-Region' }
if ($EventAudit) {
    if ($Suite -ne 'Campaign') { throw 'EventAudit requires the Campaign suite.' }
    $name += '-Events'
}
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
if (Test-Path -LiteralPath $log) { throw "Existing evidence at $log. Use a new Report directory." }
if (($JourneyInput -or $WeaponPortraits -or $StoryFrames -or $TerrainAudit) -and (Test-Path -LiteralPath (Join-Path $out ($name+'-Profile')))) {
    throw 'The input campaign requires an unused profile directory. Choose a new Report directory.'
}
$binaryHash = (Get-FileHash -LiteralPath $Executable).Hash
$scriptHash = (Get-FileHash -LiteralPath $PSCommandPath).Hash
$moduleHash = if ($EditorProject) { (Get-FileHash -LiteralPath (Join-Path $root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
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
if ($AbilityInput) { $arguments += '-abilityinput' }
if ($JourneyInput) { $arguments += '-journeyinput' }
if ($PadInput) { $arguments += '-padinput' }
if ($BranchInput) { $arguments += '-branchinput' }
if ($PrecisionInput) { $arguments += '-precisioninput' }
if ($WeaponInput) { $arguments += '-weaponinput' }
if ($WeaponTactics) { $arguments += '-weapontactics' }
if ($FirstFloor) { $arguments += '-v8firstfloor' }
if ($BalanceFixture) { $arguments += '-v8foechecks' }
if ($FlightFurnace) { $arguments += '-v8flightfurnace' }
if ($RegionAudit) {
    if ($Suite -ne 'Campaign') {throw 'RegionAudit runs with the Campaign suite.'}
    $arguments += '-v7audit'
}
if ($StoryFrames) { $arguments += '-storyframes' }
if ($WeaponPortraits) { $arguments += '-weaponportraits' }
if ($EventAudit) { $arguments += '-eventaudit' }
if ($TerrainAudit) { $arguments += '-terrainaudit' }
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
    if (($WeaponPortraits -or $StoryFrames -or $TerrainAudit) -and (Test-Path -LiteralPath $captures)) { throw "Existing capture directory: $captures" }
    $arguments += '-ForceRes'
    $arguments += @('-RenderOffScreen','-windowed','-ResX=1280','-ResY=720',"-capturefolder=`"$captures`"")
} else { $arguments += '-nullrhi' }
if ($EventAudit -and $Rendered) { $eventLaunchUtc = [DateTime]::UtcNow }
$process = Start-Process -FilePath $Executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
$watch = [Diagnostics.Stopwatch]::StartNew()
$timeout = if ($TerrainAudit) { 270 } elseif ($StoryFrames) { 410 } elseif ($WeaponPortraits) { 255 } elseif ($BranchInput) { 2540 } elseif ($JourneyInput) { 2170 } elseif ($DefensiveInput -and $FullInput) { 1540 } else { $settings.Timeout }
$timedOut = !$process.WaitForExit(1000 * $timeout)
if ($timedOut) { $process.Kill(); $process.WaitForExit() }
$content = if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw -Encoding UTF8 } else { '' }
$marker = $settings.Marker
$done = [regex]::Match($content, "(?m)$marker COMPLETE[^\r\n]*")
$failures = [regex]::Matches($content, "(?m)$marker FAIL[^\r\n]*|Fatal error:[^\r\n]*|Assertion failed:[^\r\n]*|Handled ensure[^\r\n]*")
$passed = !$timedOut -and $process.ExitCode -eq 0 -and $done.Success -and $done.Value -match 'failures=0\b' -and !$failures.Count
$result = [ordered]@{ Suite=$Suite; Seed=$Seed; Role=$role; FullInput=[bool]$FullInput; Rendered=[bool]$Rendered; ForcedFallback=[bool]$Fallback; Passed=$passed; Seconds=[math]::Round($watch.Elapsed.TotalSeconds,2); ExitCode=$process.ExitCode; TimedOut=$timedOut; Summary=$done.Value; Failures=@($failures | ForEach-Object Value); Log=$log }
$result['Executable']=$Executable
$result['SHA256']=$binaryHash
$result['EditorProject']=$EditorProject
$result['ModuleSHA256']=$moduleHash
$result['ScriptSHA256']=$scriptHash
$result['Arguments']=$arguments
if ($AbilityInput) {
    $ability = [regex]::Match($content,'ABILITY_INPUT TOTAL [^\r\n]*')
    $result['AbilitySummary']=$ability.Value
    $expectedRole = [int][bool]$Gunner
    if (!$ability.Success -or $ability.Value -notmatch "\brole=$expectedRole\b" -or $ability.Value -notmatch '\bvalid=1\b' -or
            $ability.Value -notmatch '\bskill_casts=[1-9]\d*\b' -or $ability.Value -notmatch '\bburst_casts=[1-9]\d*\b') {
        $passed=$false
        $result.Passed=$false
        $result.Failures+='Expected verified skill and burst casts by the requested role.'
    }
}
$expectedChests = 12 + [int][bool]$Detour + [int][bool]$BranchInput
if ($BranchInput) {
    $branch = [regex]::Matches($content,'BRANCH_INPUT COMPLETE elite=1 event=1 service=1 revisit=1 device=(?:keyboard|pad) rooms=2,6,9,7,9,7 relic=\d+ marked_gold=20 healed=[01] circuit=\d+ rank=[1-9]\d* price=(?:60|100) wallet=\d+\b[^\r\n]*')
    $result['BranchInput'] = $true
    $result['BranchSummary'] = @($branch | ForEach-Object Value)
    if ($branch.Count -ne 1 -or $content -match 'BRANCH_INPUT FAIL') {
        $passed=$false; $result.Passed=$false; $result.Failures += 'Expected one elite, event and service traversal with revisits.'
        $result.Failures += @([regex]::Matches($content,'BRANCH_INPUT FAIL [^\r\n]*') | ForEach-Object Value)
    }
}
if ($JourneyInput) {
    $journey = [regex]::Match($content,'JOURNEY_INPUT TOTAL [^\r\n]*')
    $returned = [regex]::Match($content,'JOURNEY_INPUT RETURN new_world=1 clean_camp=1 cold_read=1 history=1 depth=1 wins=1 record=\S+')
    $device = if ($PadInput) { 'pad' } else { 'keyboard' }
    if ($WeaponInput) {
        $primary = 3*$expectedRole
        $swaps = [regex]::Matches($content,"WEAPON_INPUT COMPLETE families=3 restored=1 device=$device role=$expectedRole primary=$primary cycles=[1-9]\d*\b")
        $hits = [regex]::Matches($content,"WEAPON_INPUT HIT device=$device family=(?<family>\d+) attempts=[1-9]\d* landed=[1-9]\d* damage=(?<damage>\d+\.\d+) attack_keys=[1-9]\d*\b")
        $result['WeaponInput'] = $true
        $result['WeaponSummary'] = @($swaps | ForEach-Object Value)
        $result['WeaponEvidence'] = @($hits | ForEach-Object Value)
        $families = @($hits | Where-Object {
            [double]::Parse($_.Groups['damage'].Value,[Globalization.CultureInfo]::InvariantCulture) -gt 0
        } | ForEach-Object { [int]$_.Groups['family'].Value } | Sort-Object -Unique)
        if ($swaps.Count -ne 1 -or $hits.Count -ne 3 -or ($families -join ',') -ne ($primary..($primary+2) -join ',') -or
            $content -match 'WEAPON_INPUT FAIL') {
            $passed = $false
            $result.Passed = $false
            $result.Failures += 'Expected direct damage with three different families, followed by the original loadout.'
            $result.Failures += @([regex]::Matches($content,'WEAPON_INPUT FAIL [^\r\n]*') | ForEach-Object Value)
        }
        $mode = if ($WeaponTactics) { 'adaptive' } else { 'control' }
        $checker = Join-Path $PSScriptRoot 'CompareWeapons.py'
        $result['WeaponTactics'] = [bool]$WeaponTactics
        $result['WeaponAnalysisHash'] = (Get-FileHash -LiteralPath $checker).Hash
        $audit = python -X utf8 $checker audit $log $mode $expectedRole ($expectedChests+1)
        if ($LASTEXITCODE) {
            $result.Passed = $passed = $false
            $result.Failures += @($audit)
            $result.Failures += @([regex]::Matches($content,'WEAPON_TACTICS (?:FAIL|UNREQUESTED) [^\r\n]*') | ForEach-Object Value)
        } else { $result['WeaponAnalysis'] = $audit | ConvertFrom-Json }
    }
    if ($PrecisionInput) {
        $exercises = [regex]::Matches($content,'PRECISION_INPUT COMPLETE aim=1 head=1 manual=1 enhanced=1 completed=1 [^\r\n]+')
        $result['PrecisionInput'] = $true
        $result['PrecisionSummary'] = @($exercises | ForEach-Object Value)
        $valid = $exercises.Count -eq 1 -and $content -notmatch 'PRECISION_INPUT FAIL'
        if ($valid) {
            $entry = $exercises[0].Value
            $valid = $entry -match "\bdevice=$device\b" -and $entry -match '\bfloor=[1-4]\b'
            foreach ($field in 'attempts','shots','triggers','uses','aim_keys','reload_keys') {
                $valid = $valid -and $entry -match "\b$field=[1-9]\d*\b"
            }
        }
        if (!$valid) {
            $passed = $false
            $result.Passed = $false
            $result.Failures += 'Missing aimed headshot, manual enhanced reload and use confirmation on the requested device.'
            $result.Failures += @([regex]::Matches($content,'PRECISION_INPUT FAIL [^\r\n]*') | ForEach-Object Value)
        }
    }
    $usage = [regex]::Match($content,'JOURNEY_INPUT ROUTE archived=1 cold_read=1 device=(?<device>keyboard|pad) opportunities=(?<windows>\d+) uses=(?<uses>\d+) text=\S[^\r\n]*')
    $result['ArchiveUsage'] = $usage.Value
    $final = [regex]::Match($content,'EXPEDITION_COMBAT_FINAL [^\r\n]*')
    $result['CombatFinal'] = $final.Value
    if (!$usage.Success -or $usage.Groups['device'].Value -ne $device -or !$final.Success -or
        [int64]$usage.Groups['windows'].Value -lt [int64]$usage.Groups['uses'].Value -or
        $final.Value -notmatch "\btriggers=$($usage.Groups['windows'].Value)\b" -or
        $final.Value -notmatch "\broute_uses=$($usage.Groups['uses'].Value) route_partial=0\b") {
        $passed = $false
        $result.Passed = $false
        $result.Failures += 'Missing or inconsistent live and cold-read route counters.'
    }
    $result['JourneyInput'] = $true
    $result['Device'] = $device
    $result['JourneySummary'] = $journey.Value
    $result['CampReturn'] = $returned.Value
    $required = @('setup','settings','camp','practice','departure','map','build','swap','compare','pause','finale','credits','return','valid')
    $missing = @($required | Where-Object { $journey.Value -notmatch "\b$_=1\b" })
    $counts = @('movement','look','menu_keys','choices','keys','cycles')
    if ($Gunner) { $counts += @('aim_keys','reload_keys') }
    if ($PadInput) { $counts += 'pad_axes'; $unused = 'mouse_axes' }
    else { $counts += 'mouse_axes'; $unused = 'pad_axes' }
    $missing += @($counts | Where-Object { $journey.Value -notmatch "\b$_=[1-9]\d*\b" })
    if (!$journey.Success -or !$returned.Success -or $missing.Count -or $content -match 'JOURNEY_INPUT FAIL' -or
        $journey.Value -notmatch "\bdevice=$device role=$expectedRole\b" -or $journey.Value -notmatch "\b$unused=0\b" -or
        $done.Value -notmatch "\bchests=$expectedChests\b" -or $done.Value -notmatch '\bfloors_finished=3\b' -or
        $content -notmatch 'ROOMINPUT_CLOCK defensive=1 dilation=1\.00\b' -or
        $content -notmatch 'ROOMINPUT_OBJECTIVE floor=4 boss_phase=\d+ locked_wedges=3\b') {
        $passed = $false
        $result.Passed = $false
        $result.Failures += "Incomplete $device journey evidence. Missing counters [$($missing -join ', ')]."
        $result.Failures += @([regex]::Matches($content,'JOURNEY_INPUT FAIL [^\r\n]*') | ForEach-Object Value)
    }
}
if ($TerrainAudit) {
    $receipt = [regex]::Matches($content,'TERRAIN_VERIFY COMPLETE failures=0 ordinary=24 elite=6 guardians=3 rooms=33 doors=([1-9]\d*) ramps=([1-9]\d*) bridges=13 spawns=660 cover=([1-9]\d*) first_waves=([1-9]\d*)\b')
    $coverage = [regex]::Matches($content,'TERRAIN_ROOM floor=([1-3]) kind=(ordinary|elite|guardian) template=(\d+) room=(\d+) seed=(-?\d+) fallback=([01]) width=(\d+) depth=(\d+)\b')
    $terrainFiles = @()
    $rooms = @{}
    $issues = @()
    $result['TerrainAudit'] = $true
    $result['TerrainSummary'] = @($receipt | ForEach-Object Value)
    $result['TerrainRooms'] = @($coverage | ForEach-Object Value)
    foreach ($entry in $coverage) {
        $g = $entry.Groups
        $slot = "$($g[1].Value)-$($g[2].Value)-$($g[3].Value)"
        if ($rooms.ContainsKey($slot)) { $issues += "Duplicate room $slot" }
        $rooms[$slot] = $true
        $terrainFiles += "floor-$($g[1].Value)-room-$($g[4].Value)-terrain-$($g[2].Value)-$($g[3].Value).png"
    }
    foreach ($floor in 1..3) {
        foreach ($kind in 'ordinary','elite','guardian') {
            $last = @{ordinary=7;elite=1;guardian=0}[$kind]
            foreach ($index in 0..$last) {
                if (!$rooms["$floor-$kind-$index"]) { $issues += "Missing $floor-$kind-$index" }
            }
        }
    }
    if ($receipt.Count -ne 1 -or [int]$receipt[0].Groups[4].Value -lt 33 -or
        $coverage.Count -ne 33 -or $content -match 'TERRAIN_FAIL' -or $done.Value -notmatch 'chests=0 bosses=0\b' -or
        ($Rendered -and $content -notmatch 'TERRAIN_MEDIA shoulder views captured=33/33\b')) {
        $issues += 'Incomplete terrain survey, traversal or first-wave coverage.'
        $issues += @([regex]::Matches($content,'TERRAIN_FAIL [^\r\n]*') | ForEach-Object Value)
    }
    if ($issues.Count) { $result.Failures += $issues; $result.Passed=$passed=$false }
}
if ($WeaponPortraits -or $StoryFrames -or ($TerrainAudit -and $Rendered)) {
    Add-Type -AssemblyName System.Drawing
    $checks=@()
    $files=@()
    $issues=@()
    if ($WeaponPortraits) {
        foreach ($family in 0..5) {
            foreach ($form in 0..2) {
                $file="weapon-f$family-v$form.png"
                $files+=$file
                $escaped=[regex]::Escape($file)
                $frames=[regex]::Matches($content,"WEAPON_PORTRAIT SAVED family=$family variant=$form action=[a-zA-Z_-]+ file=$escaped pixels=([\d\.]+)")
                if ($frames.Count -ne 1 -or [double]$frames[0].Groups[1].Value -lt 28) {
                    $issues+="No unique usable pose for $file"
                }
            }
        }
        if ($content -notmatch 'WEAPON_PORTRAIT COMPLETE saved=18 families=6 actions=18\b') {
            $issues+='Weapon coverage is incomplete.'
        }
    } elseif ($TerrainAudit) {
        $files = $terrainFiles
    } else {
        foreach ($floor in 1..3) {
            foreach ($room in 0,7,3) {
                $files+="floor-$floor-room-$room-story.png"
                if ([regex]::Matches($content,"STORY_MEDIA floor=$floor room=$room\b").Count -ne 1) {
                    $issues+="Missing story landmark on floor $floor room $room"
                }
            }
            $files+="floor-$floor-room-7-notes.png"
        }
        if ($content -notmatch 'STORY_COVERAGE exhibits=9/9 notes=3/3\b') { $issues+='Story captures are incomplete.' }
    }
    foreach ($file in $files) {
        $photo=Join-Path $captures $file
        $bmp=$null
        try {
            $bmp=[Drawing.Image]::FromFile($photo)
            if ($bmp.Width -ne 1280 -or $bmp.Height -ne 720) { $issues+="Dimensions do not match: $file" }
            $checks+=[pscustomobject]@{File=$file;SHA256=(Get-FileHash -LiteralPath $photo).Hash}
        } catch { $issues+="Unreadable capture $file" }
        finally { if ($null -ne $bmp) { $bmp.Dispose() } }
    }
    $result['SceneDirectory']=$captures
    $result['ArtProof']=$checks
    if (@($checks.SHA256 | Sort-Object -Unique).Count -ne $files.Count) {
        $issues+='Missing or duplicate rendered pose.'
    }
    if ($issues.Count) { $result.Failures+=$issues; $result.Passed=$passed=$false }
}
if ($RegionAudit -or $EventAudit -or $TerrainAudit) {
    $sweep = [regex]::Match($content,'REGION_V7 live maps ordinary_and_elite=30 links=(\d+) slopes=(\d+)')
    $sample = [regex]::Match($content,'REGION_V7 seeds=100 levels=3 deterministic_loops=300 distinct=\d+ fallback_uses=\d+ forced_loops=300')
    $result['RegionAudit'] = $true
    $result['LayoutSamples'] = $sample.Value
    $result['Traversal'] = $sweep.Value
    if (!$sample.Success -or !$sweep.Success -or [int]$sweep.Groups[1].Value -le 0 -or [int]$sweep.Groups[2].Value -le 0) {
        $passed = $false
        $result.Passed = $false
        $result.Failures += 'Missing deterministic layouts, forced fallback samples or physical traversal of all 30 arena templates.'
    }
}
if ($EventAudit) {
    $receipt = [regex]::Match($content,'EVENT_VERIFY COMPLETE cases=\d+ failures=0 events=9 stations=3\b')
    $ids = @([regex]::Matches($content,'EVENT_VERIFY id=([0-8]) floor=\d+ room=\d+ seed=-?\d+') |
        ForEach-Object { [int]$_.Groups[1].Value } | Sort-Object -Unique)
    $result['EventAudit'] = $true
    $result['EventSummary'] = $receipt.Value
    $result['EventIds'] = $ids
    $restored = @([regex]::Matches($content,'event=([2467]) reloaded receipt keeps one item and one charge') |
        ForEach-Object { [int]$_.Groups[1].Value } | Sort-Object -Unique)
    $result['RestoredPrizes'] = $restored
    if ($restored.Count -ne 4 -or $content -notmatch 'paid and challenge prize restore transactions=4/4') {
        $passed = $false
        $result.Passed = $false
        $result.Failures += 'Missing pending and claimed reward round trips for escort, salvage, smith or valve.'
    }
    if (!$receipt.Success -or $ids.Count -ne 9) {
        $passed = $false
        $result.Passed = $false
        $result.Failures += 'Missing resolution of all nine events and three stations.'
    }
    if ($Rendered) {
        $photos = @(Get-ChildItem -LiteralPath $captures -Filter 'floor-*-scene-*.png' -File -ErrorAction SilentlyContinue |
            Where-Object { $_.LastWriteTimeUtc -ge $eventLaunchUtc -and $_.Length -gt 1024 -and $_.BaseName -match 'scene-(\d+)-' } |
            ForEach-Object { [int]([regex]::Match($_.BaseName,'scene-(\d+)-').Groups[1].Value) } | Sort-Object -Unique)
        $result['SceneCount'] = $photos.Count
        $result['SceneDirectory'] = $captures
        if ($photos.Count -ne 48 -or $photos[0] -ne 0 -or $photos[-1] -ne 47 -or
            $content -notmatch 'EVENT_MEDIA shoulder views captured=48/48') {
            $passed = $false
            $result.Passed = $false
            $result.Failures += 'Expected one shoulder view per arena, guardian, entry, event and station (48 scenes).'
        }
    }
}
if ($Detour) {
    $events = [regex]::Matches($content, 'V7_DETOUR [^\r\n]+')
    $sequence = @('start=', 'entered branch=', 'branch_looted ', 'traversed quiet_room=', 'rejoined main_room=')
    $confirmed = $events.Count -eq $sequence.Count -and $done.Value -match "\bchests=$expectedChests\b" -and $done.Value -match '\bfloors_finished=3\b'
    for ($i=0; $confirmed -and $i -lt $sequence.Count; $i++) {
        $confirmed = $events[$i].Value.StartsWith('V7_DETOUR ' + $sequence[$i])
    }
    $result['DetourEvents'] = @($events | ForEach-Object Value)
    if (!$confirmed) { $passed=$false; $result.Passed=$false; $result.Failures += "Missing detour sequence, three floors or $expectedChests opened chests." }
}
$measurement = [regex]::Match($content, 'ROOMINPUT_V4 METRICS weapon=(\d+) game_seconds=([\d.]+) shield_damage=([\d.]+) health_damage=([\d.]+) attacks=(\d+) kills=(\d+)')
if ($measurement.Success) {
    $v = $measurement.Groups
    $result['Encounter'] = [ordered]@{ Weapon=[int]$v[1].Value; GameSeconds=[double]$v[2].Value; ShieldDamage=[double]$v[3].Value; HealthDamage=[double]$v[4].Value; Attacks=[int]$v[5].Value; Kills=[int]$v[6].Value }
}
$result | ConvertTo-Json -Depth 4 | Set-Content -Encoding UTF8 -LiteralPath (Join-Path $out "$name.json")
$result | ConvertTo-Json -Depth 4
if (!$passed) { exit 1 }

