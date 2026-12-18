param(
    [string]$Executable,
    [string]$EditorProject,
    [switch]$Gunner,
    [switch]$ReturnAfterGuardian,
    [switch]$Rendered,
    [switch]$LaunchEntry,
    [string]$Report = 'JourneyP1'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable = Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo.exe' }
if (!(Test-Path -LiteralPath $Executable)) { throw "Missing executable: $Executable" }
if ($LaunchEntry -and $EditorProject) { throw 'LaunchEntry requires the Windows package.' }
$out = Join-Path (Join-Path $root 'Saved') $Report
New-Item -ItemType Directory -Force -Path $out | Out-Null
$name = $(if ($Gunner) { 'Gunner' } else { 'Sword' }) + $(if ($ReturnAfterGuardian) { '-Return' } else { '-Continue' })
$name += $(if ($Rendered) { '-Rendered' } else { '-Headless' })
$log = Join-Path $out "$name.log"
if (Test-Path -LiteralPath $log) { throw "Existing evidence at $log. Use a new Report directory." }
$arguments = @()
if ($EditorProject) { $arguments += @("`"$EditorProject`"", '-game') }
$arguments += @('-p1verify', '-seed=441', '-nosplash', '-nosound', '-unattended', "-abslog=`"$log`"")
$arguments += "-UserDir=`"$(Join-Path $out ($name+'-Profile'))`""
if ($Gunner) { $arguments += '-gunner' }
if ($ReturnAfterGuardian) { $arguments += '-p1return' }
if ($Rendered) { $arguments += @('-RenderOffScreen', '-windowed', '-ResX=1280', '-ResY=720', "-capturefolder=`"$(Join-Path $out ($name+'-Images'))`"") }
else { $arguments += '-nullrhi' }
if ($LaunchEntry) {
    # Exercise the user-facing .cmd entry. Its start command detaches the game.
    $launchCommand = '"' + (Join-Path $root 'LaunchDemo.cmd') + '" ' + ($arguments -join ' ')
    $process = Start-Process -FilePath 'cmd.exe' -ArgumentList ('/d /s /c "' + $launchCommand + '"') -WindowStyle Hidden -PassThru
} else {
    $process = Start-Process -FilePath $Executable -ArgumentList $arguments -WindowStyle Hidden -PassThru
}
$watch = [Diagnostics.Stopwatch]::StartNew()
$content = ''
do {
    Start-Sleep -Milliseconds 500
    if (Test-Path -LiteralPath $log) { $content = Get-Content -LiteralPath $log -Raw -Encoding utf8 }
    if ($content -match 'JOURNEY_P1 COMPLETE|Fatal error:|Assertion failed:') { break }
    if (!$LaunchEntry -and $process.HasExited) { break }
} while ($watch.Elapsed.TotalSeconds -lt 220)
if (!$LaunchEntry -and !$process.HasExited) { $null = $process.WaitForExit(60000) }
if ($LaunchEntry -and $content -match 'JOURNEY_P1 COMPLETE') {
    $shutdown = [Diagnostics.Stopwatch]::StartNew()
    while ($content -notmatch 'LogExit: Exiting\.' -and $shutdown.Elapsed.TotalSeconds -lt 60) {
        Start-Sleep -Milliseconds 200
        $content = Get-Content -LiteralPath $log -Raw -Encoding utf8
    }
}
if (Test-Path -LiteralPath $log) { $content = Get-Content -LiteralPath $log -Raw -Encoding utf8 }
$done = [regex]::Match($content, 'JOURNEY_P1 COMPLETE[^\r\n]*')
$failures = @([regex]::Matches($content, 'JOURNEY_P1 FAIL[^\r\n]*|Fatal error:[^\r\n]*|Assertion failed:[^\r\n]*|Handled ensure[^\r\n]*') | ForEach-Object Value)
$cleanExit = if ($LaunchEntry) { $content -match 'LogExit: Exiting\.' } else { $process.HasExited -and $process.ExitCode -eq 0 }
$passed = $cleanExit -and $done.Success -and $done.Value -match 'failures=0\b' -and !$failures.Count
if (!$passed -and !$LaunchEntry -and !$process.HasExited) { $process.Kill(); $process.WaitForExit() }
$result = [ordered]@{ Passed=$passed; Summary=$done.Value; Failures=$failures; Seconds=[math]::Round($watch.Elapsed.TotalSeconds,2); Executable=$Executable; SHA256=(Get-FileHash -LiteralPath $Executable -Algorithm SHA256).Hash; LaunchEntry=[bool]$LaunchEntry; Log=$log; Combat='Injected clearing; real camp movement, dash, weapon hits and interactions. Not a human playtest.' }
$result['CleanExit']=$cleanExit
$result['ExitCode']=if (!$LaunchEntry -and $process.HasExited) { $process.ExitCode }
if ($EditorProject) { $result['ModuleSHA256']=(Get-FileHash -LiteralPath (Join-Path $root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
$result | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $out "$name.json") -Encoding utf8
$result | ConvertTo-Json -Depth 5
if (!$passed) { throw 'P1 integration verification failed.' }
