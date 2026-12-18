param(
    [string]$Executable,
    [string]$EditorProject,
    [string]$Report = ('Validation/Audio-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable = Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo.exe' }
$binary = Get-Item -LiteralPath $Executable
$out = (New-Item -ItemType Directory -Path (Join-Path (Join-Path $root Saved) $Report)).FullName
$log = Join-Path $out 'Audio.log'
$game = @()
if ($EditorProject) { $game += @(('"' + $EditorProject + '"'), '-game') }
$game += @('-audiosurvey', '-AudioMixer', '-unattended', '-NoSplash', '-RenderOffScreen', '-windowed',
    '-ResX=960', '-ResY=540', '-ExecCmds="t.MaxFPS 60"', "-abslog=`"$log`"", "-UserDir=`"$(Join-Path $out Profile)`"")
$proc = Start-Process -FilePath $binary.FullName -ArgumentList $game -PassThru -WindowStyle Hidden
$timer = [Diagnostics.Stopwatch]::StartNew()
if (!$proc.WaitForExit(180000)) {
    if (!$proc.HasExited) { $proc.Kill(); $proc.WaitForExit() }
    throw "Audio run timed out. Inspect $log"
}
$meta = [ordered]@{
    Executable=$binary.FullName
    SHA256=(Get-FileHash -LiteralPath $binary.FullName).Hash
    EditorProject=$EditorProject
    Seconds=[math]::Round($timer.Elapsed.TotalSeconds, 2)
    ExitCode=$proc.ExitCode
    Log=$log
}
if ($EditorProject) { $meta.ModuleSHA256=(Get-FileHash -LiteralPath (Join-Path $root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
$meta | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $out 'Process.json') -Encoding utf8
python -X utf8 (Join-Path $PSScriptRoot 'CheckExpeditionAudio.py') $out
if ($LASTEXITCODE -or $proc.ExitCode) { throw "Audio validation failed. Inspect $out" }
Write-Output "Audio submix verified at $out"
