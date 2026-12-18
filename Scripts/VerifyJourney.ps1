param(
    [string]$Executable,
    [string]$EditorProject,
    [switch]$Gunner,
    [switch]$ReturnAfterGuardian,
    [switch]$Ending,
    [switch]$Rendered,
    [ValidateRange(768,7680)][int]$Width = 1280,
    [ValidateRange(540,4320)][int]$Height = 720,
    [switch]$LowQuality,
    [switch]$LaunchEntry,
    [string]$Report = 'JourneyP1'
)
$ErrorActionPreference = 'Stop'
if ($Ending -and $ReturnAfterGuardian) { throw 'Choose the ending or return after the first region.' }
$root = Split-Path -Parent $PSScriptRoot
if (!$Executable) { $Executable = Join-Path $root 'Build/WindowsDemo/UE5_RogueliteDemo.exe' }
if (!(Test-Path -LiteralPath $Executable)) { throw "Missing executable: $Executable" }
if ($LaunchEntry -and $EditorProject) { throw 'LaunchEntry requires the Windows package.' }
$out = Join-Path (Join-Path $root 'Saved') $Report
New-Item -ItemType Directory -Force -Path $out | Out-Null
$name = $(if ($Gunner) { 'Gunner' } else { 'Sword' }) + $(if ($ReturnAfterGuardian) { '-Return' } else { '-Continue' })
if ($Ending) { $name = $name.Replace('-Continue','-Ending') }
$name += $(if ($Rendered) { '-Rendered' } else { '-Headless' })
if ($Rendered -and ($Width -ne 1280 -or $Height -ne 720)) { $name += "-${Width}x$Height" }
if ($LowQuality) { if (!$Rendered) { throw 'LowQuality requires Rendered.' }; $name += '-Low' }
$log = Join-Path $out "$name.log"
if (Test-Path -LiteralPath $log) { throw "Existing evidence at $log. Use a new Report directory." }
$arguments = @()
if ($EditorProject) { $arguments += @("`"$EditorProject`"", '-game') }
$arguments += @('-p1verify', '-seed=441', '-nosplash', '-nosound', '-unattended', "-abslog=`"$log`"")
$arguments += "-UserDir=`"$(Join-Path $out ($name+'-Profile'))`""
if ($Gunner) { $arguments += '-gunner' }
if ($ReturnAfterGuardian) { $arguments += '-p1return' }
if ($Ending) { $arguments += '-endingaudit' }
if ($Rendered) {
    $arguments += @('-RenderOffScreen', '-windowed', '-ForceRes', "-ResX=$Width", "-ResY=$Height", "-capturefolder=`"$(Join-Path $out ($name+'-Images'))`"")
    if ($LowQuality) { $arguments += '-ExecCmds="sg.ViewDistanceQuality 0,sg.AntiAliasingQuality 0,sg.ShadowQuality 0,sg.GlobalIlluminationQuality 0,sg.ReflectionQuality 0,sg.PostProcessQuality 0,sg.TextureQuality 0,sg.EffectsQuality 0,sg.FoliageQuality 0,sg.ShadingQuality 0,r.ScreenPercentage 100"' }
}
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
} while ($watch.Elapsed.TotalSeconds -lt $(if ($Ending){355}else{220}))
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
$result['Ending']=[bool]$Ending
$result['ScriptSHA256']=(Get-FileHash -LiteralPath $PSCommandPath -Algorithm SHA256).Hash
$result['Arguments']=$arguments
$result['Rendered']=[bool]$Rendered
if ($Rendered) {
    $result['RequestedResolution']="${Width}x$Height"
    $result['LowQuality']=[bool]$LowQuality
    $result['Images']=@(Get-ChildItem -LiteralPath (Join-Path $out ($name+'-Images')) -Filter '*.png' -File -ErrorAction SilentlyContinue | ForEach-Object Name)
    $required=@('title','camp','chest-rise','chest-prompt','chest-open','route-choice','advance-choice','guardian-chest','map-pin','map-trail','first-region-complete','returned-camp','practice-index','practice-boss','practice-reset')
    if ($Ending) {
        $required+=@('archive-letter','trial-gate','workshop-other','workshop-rifle','workshop-dagger')
        $required+=@('second-chapter','third-chapter','axis-launch','locked-1','locked-2','locked-3','ending-axis','ending-silence','ending-mill','ending-bridges','ending-helm','ending-chart','victory','credits','route-book','practice-wedge','practice-response','practice-ring')
    } else { $required+=@('last-hit','rescue-hook','rescue-lift','defeat') }
    if (!$ReturnAfterGuardian) { $required+='next-goal' }
    $missing=@($required | Where-Object { "$_.png" -notin $result.Images })
    if ($missing.Count) {
        $passed=$false
        $result.Passed=$false
        $result.Failures+=('Missing rendered captures: '+($missing -join ', '))
    }
}
$result['ExitCode']=if (!$LaunchEntry -and $process.HasExited) { $process.ExitCode }
if ($EditorProject) { $result['ModuleSHA256']=(Get-FileHash -LiteralPath (Join-Path $root 'Binaries/Win64/UnrealEditor-TP_ThirdPerson.dll')).Hash }
$result | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $out "$name.json") -Encoding utf8
$result | ConvertTo-Json -Depth 5
if (!$passed) { throw 'P1 integration verification failed.' }
