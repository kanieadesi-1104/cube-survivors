# Twelve new processes exchange progress only via the normal two save banks.
# The user directory is new and must remain isolated from real player profiles.
[CmdletBinding()]
param(
    [string]$Executable,
    [string]$EditorProject,
    [int]$Seed=441,
    [switch]$Rendered,
    [string]$Report=('Validation/Challenges-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable=Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo.exe' }
$game=(Get-Item -LiteralPath $Executable).FullName
if ($game -like '*Shipping*.exe') { throw 'Use a Development game build with fixture support.' }
$base=[IO.Path]::GetFullPath((Join-Path $root 'Saved'))
$out=[IO.Path]::GetFullPath((Join-Path $base $Report))
if (!$out.StartsWith($base+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) { throw 'Report must be under Saved.' }
if (Test-Path -LiteralPath $out) { throw "Existing evidence or profile at $out" }
$user=Join-Path $out 'ChallengeProfile'
$cfg=(New-Item -Type Directory -Path (Join-Path $user 'Saved/Config/Windows') -Force).FullName
$media=Join-Path $out 'Images'
if ($Rendered) { New-Item -ItemType Directory -Path $media | Out-Null }
# The original game used these two look settings. The old onboarding data
# should migrate only to the first slot and should not suppress the setup page.
@'
[/Script/Engine.GameUserSettings]
Version=5
[Roguelite.Controls]
MouseSensitivity=1.650000
InvertLookY=True
[Roguelite.OnboardingV1]
Lessons0=2
Lessons1=4
'@ | Set-Content -LiteralPath (Join-Path $cfg 'GameUserSettings.ini') -Encoding ascii

$phases=@('FirstWin','Depth1','Depth2','Depth3','Depth4','Depth5','Stone','Tide','Forge','Timed','SwordSet','GunnerSet')
$history=@()
$errorsFound=@()
$hash=(Get-FileHash -LiteralPath $game).Hash
$driverHash=(Get-FileHash -LiteralPath $PSCommandPath).Hash
foreach ($i in 0..11) {
    $label='{0:D2}-{1}' -f $i,$phases[$i]
    $log=Join-Path $out "$label.log"
    $launch=@()
    if ($EditorProject) { $launch+=@('"' + $EditorProject + '" -game') }
    $launch+=@('-p1verify',"-challengeaudit=$i","-seed=$Seed",'-nosound','-unattended','-nosplash',
        ('-abslog="'+$log+'"'),('-UserDir="'+$user+'"'),'-ExecCmds="t.MaxFPS 90"')
    if ($Rendered) {
        $launch+=@('-RenderOffScreen','-windowed','-ForceRes','-ResX=1280','-ResY=720',('-capturefolder="'+$media+'"'))
    } else { $launch+='-nullrhi' }
    $timer=[Diagnostics.Stopwatch]::StartNew()
    $p=Start-Process -FilePath $game -ArgumentList $launch -PassThru -WindowStyle Hidden
    $fail=@()
    if (!$p.WaitForExit(325000)) {
        if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
        $fail+="Timeout in $label"
    }
    $raw=if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw -Encoding utf8 } else { '' }
    $fail+=@([regex]::Matches($raw,'CHALLENGE FAIL[^\r\n]*|SURVEY_(?:WRITE_FAILED|RESTORE_REJECTED|SNAPSHOT_REJECTED)[^\r\n]*|Handled ensure[^\r\n]*|Fatal error:[^\r\n]*|Assertion failed:[^\r\n]*') | ForEach-Object Value)
    $done=[regex]::Match($raw,"CHALLENGE COMPLETE process=$i cases=(\d+) failures=(\d+)")
    $mode=if ($i -le 5) {0} elseif ($i -le 8) {2} elseif ($i -eq 9) {3} else {1}
    $depth=if ($i -le 5) {$i} elseif ($i -eq 9) {1} else {0}
    $region=if ($mode -eq 2) {$i-5} else {1}
    $points=if ($mode -eq 3) {9} elseif ($mode -eq 2) {29} else {117}
    $trials=if (!$i) {7} else {63}
    $role=$i%2
    $summary=[regex]::Match($raw,"CHALLENGE RESULT process=$i mode=$mode role=$role depth=$depth region=$region framesec=[0-9.]+ points=$points history=\d+ trials=$trials flags=\d+")
    $wins=[regex]::Matches($raw,'SURVEY_FINISH [^\r\n]*victory=1 [^\r\n]*saved=1')
    if (!$done.Success -or $p.ExitCode -ne 0 -or $done.Groups[2].Value -ne '0' -or !$summary.Success -or $wins.Count -ne 1 -or
        $raw -notmatch "SURVEY_BEGIN [^\r\n]*seed=$Seed role=$role mode=$mode depth=$depth retry=0" -or $raw -notmatch 'LogExit: Exiting\.') {
        $fail+="Missing or incorrect process, win, save or exit result in $label"
    }
    if ($Rendered) {
        $expected=@('modes','depth','result')
        if ($i -ge 10) { $expected+='fixed' }
        foreach ($shot in $expected) {
            $file=Join-Path $media ('{0:D2}-{1}.png' -f $i,$shot)
            if (!(Test-Path -LiteralPath $file -PathType Leaf) -or (Get-Item -LiteralPath $file).Length -lt 1000) { $fail+="Missing $file" }
        }
    }
    $history+=[ordered]@{Phase=$label;PID=$p.Id;ExitCode=$p.ExitCode;Seconds=[Math]::Round($timer.Elapsed.TotalSeconds,2);
        Cases=[int]$done.Groups[1].Value;Result=$summary.Value;Arguments=$launch;Log=$log;Failures=$fail}
    $errorsFound+=$fail
    if ((Get-FileHash -LiteralPath $game).Hash -ne $hash) { $errorsFound+='Game executable changed between processes.' }
    $result=[ordered]@{Passed=(!$errorsFound.Count -and $history.Count -eq 12);Seed=$Seed;Executable=$game;SHA256=$hash;
        ScriptSHA256=$driverHash;Rendered=[bool]$Rendered;Failures=$errorsFound;History=$history
        Scope='Isolated legacy preferences, campaign, depths 1-5, three regions, timed run, both fixed builds, retries and trial receipts. Injected placement, kills and trial signals. Not a playtest.'}
    if ($EditorProject) { $result.ModuleSHA256=(Get-FileHash -LiteralPath (Join-Path $root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
    $result | ConvertTo-Json -Depth 7 | Set-Content -LiteralPath (Join-Path $out 'Challenges.json') -Encoding utf8
    Write-Host "$label $($done.Value)"
    if ($errorsFound.Count) { $errorsFound; throw "Challenge chain stopped. Inspect $log" }
}
Write-Host "Verified $out"
