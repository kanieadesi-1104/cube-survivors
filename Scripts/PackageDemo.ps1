param(
    [switch]$CandidateOnly,
    [string]$EngineRoot,
    [ValidateSet('Development','Shipping')][string]$Configuration = 'Development',
    [ValidateRange(1,128)][int]$MaxActions = 3,
    [switch]$SkipEditorBuild
)

$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ProjectBuild.ps1')
$context = Get-CubeBuildContext $EngineRoot
if (!$SkipEditorBuild) {
    & (Join-Path $PSScriptRoot 'BuildEditor.ps1') -EngineRoot $context.Engine -MaxActions $MaxActions
}
$report = New-CubeBuildReport $context.Root "Windows-$Configuration"
$log = Join-Path $report 'Package.log'
Write-Host "Cooking UE $($context.Version) for Win64 $Configuration. Log: $log"
$uatArgs = @('BuildCookRun', "-project=$($context.Project)", '-nop4', '-platform=Win64',
    "-clientconfig=$Configuration", '-build', '-skipbuildeditor', '-cook', '-stage', '-pak',
    '-unattended', '-utf8output', '-nodebuginfo', '-prereqs', '-map=/Game/Roguelite/Maps/RogueliteArena',
    "-ubtargs=-NoHotReloadFromIDE -MaxParallelActions=$MaxActions")
& $context.UAT @uatArgs *> $log
$code = $LASTEXITCODE
if ($code -ne 0) {
    Get-Content -LiteralPath $log -Tail 100
    throw "BuildCookRun failed ($code)."
}

# UAT owns the stage. Copy to a fresh sibling directory before swapping a tested candidate.
$stage = (Get-Item -LiteralPath (Join-Path $context.Root 'Saved/StagedBuilds/Windows')).FullName
$boot = 'UE5_RogueliteDemo.exe'
$game = 'UE5_RogueliteDemo/Binaries/Win64/UE5_RogueliteDemo' + $(if ($Configuration -eq 'Shipping') { '-Win64-Shipping' }) + '.exe'
foreach ($item in @($boot,$game)) {
    if (!(Test-Path -LiteralPath (Join-Path $stage $item) -PathType Leaf)) { throw "Missing stage file $item" }
}
$build = Join-Path $context.Root 'Build'
$id = Split-Path -Leaf $report
$candidate = Join-Path $build "Candidates/$id"
New-Item -ItemType Directory -Path $candidate | Out-Null
& robocopy.exe $stage $candidate /E /R:2 /W:1 /NFL /NDL /NJH /NJS /NP /XD Saved /XF *.pdb | Out-Null
if ($LASTEXITCODE -ge 8) { throw "Staging copy failed ($LASTEXITCODE)" }
if ($Configuration -eq 'Shipping') {
    # Only the bootstrap is renamed. Its embedded resource locates the native game.
    Rename-Item -LiteralPath (Join-Path $candidate $boot) -NewName 'CubeSurvivors.exe'
}
$guide = Join-Path $context.Root 'docs/play.md'
Copy-Item -LiteralPath $guide -Destination (Join-Path $candidate '操作指南.md')
Copy-Item -LiteralPath $guide -Destination (Join-Path $candidate 'README.txt')
foreach ($manual in @('builds.md','exploration.md','enemies.md')) {
    $source = Join-Path $context.Root "docs/$manual"
    $markdown = [IO.File]::ReadAllText($source).Replace('](play.md)','](操作指南.md)')
    [IO.File]::WriteAllText((Join-Path $candidate $manual), $markdown, [Text.UTF8Encoding]::new($false))
}
$licenses = Join-Path $candidate 'Licenses'
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
Get-ChildItem -LiteralPath (Join-Path $context.Root 'Content/ThirdParty/Quaternius/OriginalPacks') -Filter '*License.txt' |
    Copy-Item -Destination $licenses
$content = Get-ChildItem -LiteralPath (Join-Path $candidate 'UE5_RogueliteDemo/Content/Paks') -File
if (!($content | Where-Object Extension -eq '.pak')) { throw 'Stage contains no cooked game pak.' }
# Cover native DLLs, prerequisites, licences and the guides, as well as the executable and paks.
$files = @(Get-ChildItem -LiteralPath $candidate -Recurse -File -Force | Sort-Object FullName | ForEach-Object FullName)
$hashes = foreach ($file in $files) {
    $artifact = Get-CubeArtifact $candidate $file
    "$($artifact.sha256)  $($artifact.name)"
}
$sums = Join-Path $candidate 'SHA256SUMS.txt'
[IO.File]::WriteAllLines($sums,[string[]]$hashes,[Text.UTF8Encoding]::new($false))
$files += $sums
Write-CubeBuildReport $context $Configuration $report $candidate $files
Write-Host "Windows candidate: $candidate"
if (!$CandidateOnly) {
    & (Join-Path $PSScriptRoot 'PublishWindows.ps1') -BuildReport (Join-Path $report 'Build.json')
}
exit 0

