# Each phase starts a new game process with only the preceding user folder.
# This protocol uses injected room clears. It never runs against a live slot.
[CmdletBinding()]
param(
    [string]$Executable,
    [string]$EditorProject,
    [switch]$Gunner,
    [string]$Report = ('Validation/Recovery-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable=Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo.exe' }
$game=(Get-Item -LiteralPath $Executable).FullName
if ($game -match '-Shipping\.exe$') { throw 'Use Development for recovery probes.' }
$role=if ($Gunner) { 'Gunner' } else { 'Sword' }
$target=Join-Path (Join-Path (Join-Path $root Saved) $Report) $role
$out=(New-Item -ItemType Directory -Path $target).FullName
$user=(New-Item -ItemType Directory -Path (Join-Path $out 'RecoveryProfile')).FullName
$history=@()
$errorsFound=@()
$last=''
$adventure=''
$labels=@('Unclaimed','Trade','Interrupted','Advance','Retry','Slots')
for ($step=0; $step -lt $labels.Count; ++$step) {
    $log=Join-Path $out ("{0}-{1}.log" -f $step,$labels[$step])
    $seed=if ($step -eq 0) {441} else {917+$step}
    $argsForGame=@()
    if ($EditorProject) { $argsForGame+=@("`"$EditorProject`"","-game") }
    $argsForGame+=@('-p1verify',"-recoveryaudit=$step","-seed=$seed",'-nullrhi','-nosound','-unattended','-nosplash',
        "-abslog=`"$log`"", "-UserDir=`"$user`"", '-ExecCmds="t.MaxFPS 90"')
    if ($Gunner) { $argsForGame+='-gunner' }
    $timer=[Diagnostics.Stopwatch]::StartNew()
    $p=Start-Process -FilePath $game -ArgumentList $argsForGame -WindowStyle Hidden -PassThru
    if (!$p.WaitForExit(175000)) {
        if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
        $errorsFound+="Process $step timed out"
    }
    $raw=if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Raw -Encoding UTF8 } else { '' }
    $fail=@([regex]::Matches($raw,'RECOVERY FAIL[^\r\n]*|SURVEY_(?:WRITE_FAILED|RESTORE_REJECTED|SNAPSHOT_REJECTED)[^\r\n]*|Handled ensure[^\r\n]*|Fatal error:[^\r\n]*|Assertion failed:[^\r\n]*') | ForEach-Object Value)
    $done=[regex]::Match($raw,"RECOVERY COMPLETE process=$step cases=(\d+) failures=(\d+)")
    if (!$done.Success -or $p.ExitCode -ne 0 -or $done.Groups[2].Value -ne '0') { $fail+="Process $step ended without a clean result" }
    $before=[regex]::Match($raw,'RECOVERY LOAD (hash=[^\r\n]+)').Groups[1].Value
    $after=[regex]::Match($raw,'RECOVERY SAVE (hash=[^\r\n]+)').Groups[1].Value
    if ($step -gt 0 -and $step -lt 5 -and (!$last -or $last -cne $before)) { $fail+="Snapshot changed across boot $step" }
    if ($step -lt 4) {
        if ($after -notmatch '^hash=[a-f0-9]{8} id=([a-f0-9]+) seed=441 ') { $fail+="Missing boundary record at $step" }
        elseif ($step -eq 0) { $adventure=$Matches[1] }
        elseif ($Matches[1] -ne $adventure) { $fail+="Adventure identity changed in phase $step" }
        if ($step -eq 2) {
            $safe=[regex]::Match($raw,'RECOVERY SAFE (hash=[^\r\n]+)').Groups[1].Value
            if (!$safe -or $safe -cne $after) { $fail+='Combat superseded the safe checkpoint' }
        }
    }
    $last=$after
    $history+=[ordered]@{Phase=$labels[$step];PID=$p.Id;ExitCode=$p.ExitCode;Duration=[math]::Round($timer.Elapsed.TotalSeconds,2);
        Cases=[int]$done.Groups[1].Value;Loaded=$before;Saved=$after;Log=$log;Failures=$fail}
    Write-Host "$role $($labels[$step]) $($done.Value)"
    if ($fail.Count) { $errorsFound+=$fail;break }
}
$reportData=[ordered]@{
    Role=$role;Passed=(!$errorsFound.Count -and $history.Count -eq 6);Failures=$errorsFound
    Executable=$game;SHA256=(Get-FileHash -LiteralPath $game).Hash;EditorProject=$EditorProject
    Scope='Six independent processes. Injected kills and placements, actual game saves, menu actions and one paid purchase.'
    History=$history
}
if ($EditorProject) { $reportData.ModuleSHA256=(Get-FileHash -LiteralPath (Join-Path $root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
$reportData | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $out 'Recovery.json') -Encoding UTF8
if (!$reportData.Passed) { $errorsFound; throw "Recovery chain failed. Inspect $out" }
Write-Host "Verified $out"
