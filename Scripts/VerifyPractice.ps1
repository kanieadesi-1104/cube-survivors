param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$Report,
    [switch]$Gunner,
    [switch]$Rendered,
    [switch]$Detail,
    [switch]$LowFlash,
    [ValidateRange(0,2)][int]$Palette=0,
    [ValidateRange(960,3840)][int]$Width=1920,
    [ValidateRange(540,2160)][int]$Height=1080
)
$ErrorActionPreference='Stop'
$root = Split-Path -Parent $PSScriptRoot
$game = (Get-Item -LiteralPath $Executable).FullName
if ($game -match 'Shipping.exe$') { throw 'A Development game is required.' }
$dir = Join-Path (Join-Path $root 'Saved') $Report
if (Test-Path -LiteralPath $dir) { throw "Use a new evidence folder: $dir" }
$dir = (New-Item -ItemType Directory -Path $dir).FullName
$hash = (Get-FileHash -LiteralPath $game).Hash
$log = Join-Path $dir 'Practice.log'
$images = (New-Item -ItemType Directory -Path (Join-Path $dir 'Images')).FullName
$launch = @('-p1verify','-speciesaudit',"-speciespalette=$Palette",'-nosplash','-nosound','-unattended',
    ('-abslog="'+$log+'"'),('-UserDir="'+(Join-Path $dir 'User')+'"'))
if ($Gunner) { $launch += '-gunner' }
if ($Detail) { $launch += '-speciesdetail' }
if ($LowFlash) { $launch += '-specieslowflash' }
if ($Rendered) {
    Add-Type -AssemblyName System.Drawing
    $launch += @('-RenderOffScreen','-windowed','-ForceRes',"-ResX=$Width","-ResY=$Height",('-capturefolder="'+$images+'"'))
} else { $launch += '-nullrhi' }
$watch=[Diagnostics.Stopwatch]::StartNew()
$process=Start-Process -FilePath $game -ArgumentList $launch -WindowStyle Hidden -PassThru
$timedOut=!$process.WaitForExit(300000)
if ($timedOut) { $process.Kill(); $process.WaitForExit() }
$text=if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log -Encoding utf8 -Raw } else { '' }
$issues=@([regex]::Matches($text,'(?:SPECIES_AUDIT FAIL|Fatal error:|Assertion failed|Handled ensure)[^\r\n]*') | ForEach-Object Value)
$details=if ($Detail){28}else{0}
$expected=if ($Rendered){28+$details}else{0}
$summary=[regex]::Matches($text,"SPECIES_AUDIT COMPLETE species=28 warnings=28 details=$details images=$expected failures=0 restored=1\b")
if ($timedOut -or $process.ExitCode -ne 0 -or $summary.Count -ne 1 -or $text -notmatch 'LogExit: Exiting\.') {
    $issues+='Incorrect completion count, crash or timeout.'
}
$stages=@('warn')
if ($Detail) { $stages+='detail' }
$rows=@()
$proof=@()
foreach ($id in 0..27) {
    $tag='{0:D2}' -f $id
    $seen=[regex]::Matches($text,("SPECIES_AUDIT PASS id="+$tag+" key=([A-Za-z0-9_]+)\b"))
    if ($seen.Count -ne 1) { $issues+="Missing or repeated encounter $tag"; continue }
    $key=$seen[0].Groups[1].Value
    $rows+=$key
    foreach ($stage in $stages) {
        $name="$tag-$key-$stage.png"
        $frames=[regex]::Matches($text,"SPECIES_AUDIT FRAME id=$tag key=$key stage=$stage captured=$([int][bool]$Rendered)\b")
        if ($frames.Count -ne 1) { $issues+="Missing or repeated frame $name" }
        if (!$Rendered) { continue }
        $path=Join-Path $images $name
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { $issues+="Missing $name"; continue }
        $bitmap=$null
        try {
            $bitmap=[Drawing.Image]::FromFile($path)
            if ($bitmap.Width -ne $Width -or $bitmap.Height -ne $Height) { $issues+="Unexpected dimensions for $name" }
            $proof+=[ordered]@{File=$name;SHA256=(Get-FileHash -LiteralPath $path).Hash}
        } catch { $issues+="Unreadable frame $name" }
        finally { if ($null -ne $bitmap) { $bitmap.Dispose() } }
    }
}
if (@($rows|Sort-Object -Unique).Count -ne 28 -or $rows[0] -ne 'Grunt' -or $rows[-1] -ne 'ZeroCore') {
    $issues+='Species roster is incomplete or incorrect.'
}
if (@(Get-ChildItem -LiteralPath $images -File -Filter '*.png').Count -ne $expected -or
    @($proof | ForEach-Object { $_.SHA256 } | Sort-Object -Unique).Count -ne $expected) { $issues+='Missing, extra or duplicate images.' }
if ((Get-FileHash -LiteralPath $game).Hash -ne $hash) { $issues+='The game executable changed during the run.' }
$result=[ordered]@{
    Passed=(!$issues.Count); Executable=$game; SHA256=$hash; ScriptSHA256=(Get-FileHash -LiteralPath $PSCommandPath).Hash
    ExitCode=$process.ExitCode; Seconds=[Math]::Round($watch.Elapsed.TotalSeconds,2); Arguments=$launch; Log=$log
    Summary=@($summary | ForEach-Object Value); Roster=$rows; Images=$proof; Failures=$issues
    Scope='Injected training encounters in the playable camp. Image presence and dimensions do not establish readability.'
}
$result|ConvertTo-Json -Depth 5|Set-Content -LiteralPath (Join-Path $dir 'Practice.json') -Encoding utf8
$issues
$result.Summary
if ($issues.Count) { throw "Practice audit failed: $log" }
