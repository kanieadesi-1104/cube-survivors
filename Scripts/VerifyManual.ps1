param(
    [Parameter(Mandatory)][string]$Executable,
    [string]$EditorProject,
    [string]$Report=('Validation/Manual-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff')),
    [switch]$Rendered,
    [ValidateRange(15,240)][int]$Fps=60
)
$ErrorActionPreference='Stop'
$exe=(Get-Item -LiteralPath $Executable).FullName
$root=Split-Path -Parent $PSScriptRoot
$base=[IO.Path]::GetFullPath((Join-Path $root 'Saved'))
$path=[IO.Path]::GetFullPath((Join-Path $base $Report))
if (!$path.StartsWith($base+[IO.Path]::DirectorySeparatorChar,[StringComparison]::OrdinalIgnoreCase)) { throw 'Report must be under Saved.' }
$out=(New-Item -ItemType Directory -Force -Path $path).FullName
$id="Manual-$Fps"+$(if($Rendered){'-Rendered'}else{'-Headless'})
$log=Join-Path $out "$id.log"
if (Test-Path -LiteralPath $log) {throw "Existing run $log"}
$userDir=Join-Path $out "$id-User"
if (Test-Path -LiteralPath $userDir) { throw "Refusing to reuse $userDir" }
$flags=@()
if ($EditorProject) { $flags+=@('"'+$EditorProject+'" -game') }
$flags+=@('-manualverify','-seed=441','-nosplash','-nosound','-unattended',('-UserDir="'+$userDir+'"'),('-abslog="'+$log+'"'),('-ExecCmds="t.MaxFPS '+$Fps+'"'))
if($Rendered){$flags+=@('-RenderOffScreen','-windowed','-ForceRes','-ResX=1280','-ResY=720')}else{$flags+='-nullrhi'}
$sha=(Get-FileHash -LiteralPath $exe).Hash
$clock=[Diagnostics.Stopwatch]::StartNew()
$proc=Start-Process -FilePath $exe -ArgumentList $flags -WindowStyle Hidden -PassThru
$timeout=!$proc.WaitForExit(175000)
if($timeout -and !$proc.HasExited){$proc.Kill();$proc.WaitForExit()}
$content=if(Test-Path -LiteralPath $log){Get-Content -LiteralPath $log -Raw -Encoding utf8}else{''}
$done=[regex]::Match($content,'MANUAL_V2 COMPLETE failures=\d+').Value
$bad=@([regex]::Matches($content,'(MANUAL_V2 FAIL|Fatal error:|Assertion failed:|Handled ensure)[^\r\n]*')|ForEach-Object Value)
$count=[regex]::Matches($content,'MANUAL_V2 PASS ').Count
$ok=!$timeout -and $proc.ExitCode -eq 0 -and $done -eq 'MANUAL_V2 COMPLETE failures=0' -and !$bad.Count -and $count -ge 20 -and $content -match 'LogExit: Exiting\.'
$result=[ordered]@{Executable=$exe;SHA256=$sha;ScriptSHA256=(Get-FileHash -LiteralPath $PSCommandPath).Hash;Arguments=$flags;Seconds=[math]::Round($clock.Elapsed.TotalSeconds,2);Passed=$ok;FailureLines=$bad;Count=$count;Summary=$done;ExitCode=$proc.ExitCode;TimedOut=$timeout;Log=$log}
$result['Scope']='Isolated manual aiming, switching, pause, occlusion and focus loss. Scripted scene, injected inputs.'
if ($EditorProject) { $result['ModuleSHA256']=(Get-FileHash -LiteralPath (Join-Path $root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
$result|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $out "$id.json") -Encoding utf8
"$id $done checks=$count exit=$($proc.ExitCode)"
if(!$ok){$bad;throw "Combat regression failed, see $log"}
