param(
    [Parameter(Mandatory)][string]$BuildReport,
    [string]$Package,
    [switch]$AllowProfile
)
$ErrorActionPreference = 'Stop'
$report = Get-Content -LiteralPath $BuildReport -Encoding UTF8 -Raw | ConvertFrom-Json
if (!$Package) { $Package = $report.output }
$stage = (Get-Item -LiteralPath $Package).FullName
$prefix = $stage.TrimEnd([char]92) + '\'
$game = 'UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo' + $(if ($report.configuration -eq 'Shipping') { '-Win64-Shipping' }) + '.exe'
$expected = @{}
foreach ($entry in $report.artifacts) {
    $name = $entry.name
    if (!$name -or $expected.ContainsKey($name) -or $name -match '(^|/)\.\.?/|[\\:]|^/') { throw "Invalid or repeated entry: $name" }
    $expected[$name]=$entry
}
$boot = if ($report.configuration -eq 'Shipping') { 'CubeSurvivors.exe' } else { 'UE5_RogueliteDemo.exe' }
foreach ($required in @($boot,$game,'UE5_RogueliteDemo/Content/Splash/Splash.bmp','SHA256SUMS.txt','操作指南.md','builds.md','exploration.md','enemies.md')) {
    if (!$expected.ContainsKey($required)) { throw "Missing from build report: $required" }
}
if (!($expected.Keys -match '^UE5_RogueliteDemo/Content/Paks/.*\.pak$')) { throw 'Missing game content.' }
$hashes = @{}
$pending = [Collections.Generic.Stack[string]]::new()
$pending.Push($stage)
while ($pending.Count) {
    $dir = $pending.Pop()
    if ((Get-Item -LiteralPath $dir -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked directory: $dir" }
    foreach ($item in Get-ChildItem -LiteralPath $dir -Force) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked item: $($item.FullName)" }
        $name=$item.FullName.Substring($prefix.Length).Replace('\','/')
        if ($AllowProfile -and $name -eq 'UE5_RogueliteDemo/Saved' -and $item.PSIsContainer) { continue }
        if ($item.PSIsContainer) { $pending.Push($item.FullName); continue }
        if (!$expected.ContainsKey($name)) { throw "Unlisted file in package: $name" }
        $sha=(Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash
        if ($item.Length -ne $expected[$name].bytes -or $sha -ne $expected[$name].sha256) { throw "Package file changed: $name" }
        $hashes[$name]=$sha
    }
}
if ($hashes.Count -ne $expected.Count) {
    $missing = @($expected.Keys | Where-Object { !$hashes.ContainsKey($_) })
    throw "Missing package files: $($missing -join ', ')"
}
$verified = $hashes.Count
$hashes.Remove('SHA256SUMS.txt')
foreach ($line in (Get-Content -LiteralPath (Join-Path $stage 'SHA256SUMS.txt') -Encoding UTF8)) {
    if ($line -notmatch '^([A-Fa-f0-9]{64})  (.+)$') { throw "Malformed checksum: $line" }
    if ($hashes[$Matches[2]] -ne $Matches[1]) { throw "Incorrect or duplicate checksum: $line" }
    $hashes.Remove($Matches[2])
}
if ($hashes.Count) { throw 'Checksum file is incomplete.' }
[pscustomobject]@{ Path=$stage; Files=$verified; Passed=$true; Configuration=$report.configuration; SHA256=$expected[$game].sha256 }
