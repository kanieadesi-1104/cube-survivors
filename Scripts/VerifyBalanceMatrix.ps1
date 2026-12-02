param(
    [Parameter(Mandatory)][string]$Report,
    [string]$Executable,
    [ValidateSet('Legacy','A','B')][string[]]$Profiles = @('Legacy','A','B'),
    [int[]]$Seeds = @(441,701,812),
    [int[]]$FrameRates = @(30,60,120),
    [ValidateRange(1,8)][int]$Concurrency = 3,
    [switch]$FirstFloor,
    [switch]$DefensiveInput
)
$ErrorActionPreference = 'Stop'
$verifier = Join-Path $PSScriptRoot 'VerifyCampaign.ps1'
$cases = foreach ($seedNumber in $Seeds) {
    foreach ($profileName in $Profiles) {
        foreach ($gunner in $false,$true) {
            foreach ($rate in $FrameRates) {
                [pscustomobject]@{Seed=$seedNumber; Profile=$profileName; Gunner=$gunner; FPS=$rate}
            }
        }
    }
}
$shellPath = (Get-Process -Id $PID).Path
$runFloor = $FirstFloor.IsPresent
$useDefense = $DefensiveInput.IsPresent
$results = $cases | ForEach-Object -Parallel {
    $case = $_
    $params = @('-NoProfile','-File',$using:verifier,'-Suite','Input','-Seed',$case.Seed,
        '-Profile',$case.Profile,'-Fps',$case.FPS,'-Pressure','-Report',$using:Report)
    if ($case.Gunner) { $params += '-Gunner' }
    if ($using:runFloor) { $params += '-FirstFloor' }
    if ($using:useDefense) { $params += '-DefensiveInput' }
    if ($using:Executable) { $params += @('-Executable',$using:Executable) }
    & $using:shellPath @params | Out-Null
    [pscustomobject]@{Seed=$case.Seed; Profile=$case.Profile; Gunner=$case.Gunner; FPS=$case.FPS; ExitCode=$LASTEXITCODE}
} -ThrottleLimit $Concurrency
$results | Sort-Object Seed,Profile,Gunner,FPS | Format-Table
if (@($results | Where-Object ExitCode -ne 0).Count) { exit 1 }
