param([int]$Concurrency = 4, [string]$Report = 'BuildV6/Release', [string]$Executable = '')

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path (Join-Path $root 'Saved') $Report
New-Item -ItemType Directory -Path $out -Force | Out-Null
$pwsh = (Get-Process -Id $PID).Path
$queue = [Collections.Generic.List[object]]::new()
function Add-Case ([string[]]$Flags) { $queue.Add($Flags) }
Add-Case @('-Suite','Routes','-Fps','60')
Add-Case @('-Route','1','-Seed','441','-FullInput','-Paid','-Fps','60')
Add-Case @('-Route','2','-Seed','441','-FullInput','-RankB','-Fps','60')
Add-Case @('-Route','3','-Seed','701','-FullInput','-RankB','-Fps','60')
Add-Case @('-Route','4','-Seed','812','-FullInput','-RankB','-Fps','60')
Add-Case @('-Route','1','-Seed','701','-FullInput','-BossOnly','-Fps','60')
foreach ($seed in 441,701,812) {
    foreach ($route in 1..4) {
        if (($seed -eq 441 -and $route -in 1,2) -or ($seed -eq 701 -and $route -eq 3) -or ($seed -eq 812 -and $route -eq 4)) { continue }
        Add-Case @('-Route',"$route",'-Seed',"$seed",'-Fps','60')
    }
}
foreach ($route in 1..4) { Add-Case @('-Route',"$route",'-Seed','441','-Baseline','-Fps','60') }
foreach ($fps in 30,120) { Add-Case @('-Suite','Routes','-Fps',"$fps") }
foreach ($fps in 30,60,120) { Add-Case @('-Suite','Weapons','-Fps',"$fps") }
Add-Case @('-Suite','Enemies','-Fps','60')
Add-Case @('-Suite','Campaign','-Seed','441','-Fps','60')
foreach ($route in 1,2) { Add-Case @('-Route',"$route",'-Seed','441','-Rendered','-RoomMedia','-Paid','-Fps','60') }
$active = [Collections.Generic.List[object]]::new()
$failed = 0
while ($queue.Count -or $active.Count) {
    foreach ($case in @($active.ToArray())) {
        if (!$case.Process.HasExited) { continue }
        if ($case.Process.ExitCode -ne 0) { ++$failed }
        Write-Output ("exit {0} {1}" -f $case.Process.ExitCode, ($case.Args -join ' '))
        $active.Remove($case) | Out-Null
    }
    while ($queue.Count -and $active.Count -lt $Concurrency) {
        $argList = $queue[0]
        if ($argList -contains '-Rendered' -and @($active | Where-Object { $_.Args -contains '-Rendered' }).Count) { break }
        $queue.RemoveAt(0)
        $argsForTest = @('-NoProfile','-File',(Join-Path $PSScriptRoot 'VerifyCampaign.ps1'),'-Report',$Report) + $argList
        if ($argList -contains '-FullInput') { $argsForTest += '-MenuKeys' }
        if ($Executable) { $argsForTest += @('-Executable',$Executable) }
        $process = Start-Process $pwsh -ArgumentList $argsForTest -WindowStyle Hidden -PassThru
        $active.Add([pscustomobject]@{Process=$process;Args=$argList})
        Write-Output ("start {0} {1}" -f $process.Id, ($argList -join ' '))
    }
    if ($active.Count) { Start-Sleep -Seconds 2 }
}
exit ([int]($failed -gt 0))
