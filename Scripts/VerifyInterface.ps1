[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Executable,
    [string]$EditorProject,
    [string]$Report=('Validation/Interface-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff')),
    [switch]$Rendered,
    [ValidateRange(768,7680)][int]$Width=1280,
    [ValidateRange(540,4320)][int]$Height=720,
    [ValidateRange(20,240)][int]$Fps=60
)
$ErrorActionPreference='Stop'
$game=(Get-Item -LiteralPath $Executable).FullName
if ($game -like '*Shipping*.exe') { throw 'Interface audit requires a Development executable.' }
$base=[IO.Path]::GetFullPath((Join-Path (Split-Path -Parent $PSScriptRoot) 'Saved'))
$path=[IO.Path]::GetFullPath((Join-Path $base $Report))
if (!$path.StartsWith($base+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) { throw 'Report must be under Saved.' }
if (Test-Path -LiteralPath $path) { throw "Existing evidence at $path" }
New-Item -Type Directory -Path $path | Out-Null
$user=Join-Path $path 'InterfaceProfile'
$images=Join-Path $path 'Images'
if ($Rendered) {New-Item -Type Directory -Path $images | Out-Null}
$proof=[ordered]@{
    Passed=$false; Executable=$game; SHA256=(Get-FileHash -LiteralPath $game).Hash
    ScriptSHA256=(Get-FileHash -LiteralPath $PSCommandPath).Hash
    Scope='Slate and PlayerInput events. Resolution preview checks mode state and rollback, not a physical monitor or physical controller.'
    Rendered=[bool]$Rendered;Fps=$Fps;Runs=@();Failures=@();Captures=@()
}
if ($EditorProject) {
    $proof['ModuleSHA256']=(Get-FileHash -LiteralPath (Join-Path (Split-Path $EditorProject) 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash
}
foreach ($i in 0,1) {
    $file=Join-Path $path "Interface-$i.log"
    $flags=@()
    if ($EditorProject) { $flags+='"'+$EditorProject+'" -game' }
    $flags+=@('-p1verify',"-interfaceaudit=$i",'-nosplash','-nosound','-unattended','-seed=441',
        ('-UserDir="'+$user+'"'),('-abslog="'+$file+'"'),('-ExecCmds="t.MaxFPS '+$Fps+'"'),'-windowed')
    if ($Rendered) {
        $flags+=@('-RenderOffScreen','-ForceRes',"-ResX=$Width","-ResY=$Height",('-capturefolder="'+$images+'"'))
    } else { $flags+='-nullrhi' }
    $time=[Diagnostics.Stopwatch]::StartNew()
    $child=Start-Process -FilePath $game -ArgumentList $flags -WindowStyle Hidden -PassThru
    $timeout=!$child.WaitForExit(120000)
    if ($timeout -and !$child.HasExited) { $child.Kill();$child.WaitForExit() }
    $body=if (Test-Path -LiteralPath $file) { Get-Content -LiteralPath $file -Raw -Encoding utf8 }else{''}
    $complete=[regex]::Match($body,"INTERFACE COMPLETE process=$i cases=(\d+) failures=0\b")
    $bad=@([regex]::Matches($body,'(INTERFACE FAIL|Fatal error:|Assertion failed:|Handled ensure|Unhandled Exception)[^\r\n]*')|ForEach-Object Value)
    $min=if ($i) {11} elseif ($Rendered) {39} else {35}
    $count=[regex]::Matches($body,"INTERFACE PASS process=$i ").Count
    if (!$complete.Success -or $count -lt $min -or $count -ne [int]$complete.Groups[1].Value) {$bad+="Incomplete interface assertions in process $i"}
    if ($timeout -or $child.ExitCode -or $body -notmatch 'LogExit: Exiting\.') { $bad+="Unclean exit for process $i" }
    $proof.Runs+=[ordered]@{Process=$i;Log=$file;Arguments=$flags;Count=$count;Elapsed=[math]::Round($time.Elapsed.TotalSeconds,2)
        ExitCode=$child.ExitCode;TimedOut=$timeout;Summary=$complete.Value;Look=[regex]::Match($body,'INTERFACE LOOK [^\r\n]+').Value}
    $proof.Failures+=$bad
    if ($bad.Count) { break }
}
if ($Rendered) {
    Add-Type -AssemblyName System.Drawing
    foreach ($name in 'keyboard-list','pad-remap','caption-large','palette','volume','hud-large','reticle','display-preview','camp-large') {
        $file=Join-Path $images "$name.png"
        if (!(Test-Path -LiteralPath $file)) { $proof.Failures+="Missing capture $name"; continue }
        $image=[System.Drawing.Image]::FromFile($file)
        try {
            $proof.Captures+=[ordered]@{File=$file;Width=$image.Width;Height=$image.Height;SHA256=(Get-FileHash -LiteralPath $file).Hash}
            if ($name -notin 'display-preview','camp-large' -and ($image.Width -ne $Width -or $image.Height -ne $Height)) { $proof.Failures+="Unexpected viewport $name" }
        } finally { $image.Dispose() }
    }
}
$proof.Passed=$proof.Runs.Count -eq 2 -and !$proof.Failures.Count
$proof|ConvertTo-Json -Depth 6|Set-Content -LiteralPath (Join-Path $path 'Interface.json') -Encoding utf8
$proof.Runs | ForEach-Object { [pscustomobject]$_ } | Format-Table Process,Count,Elapsed,Summary,Look -Wrap
if (!$proof.Passed) { $proof.Failures;throw 'Interface audit failed' }
