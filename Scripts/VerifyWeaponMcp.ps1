param([string]$Report = 'WeaponV5Published', [switch]$WithRoutes, [switch]$WithFlightMeshes,
    [ValidateRange(1,65535)][int]$Port = 8000, [switch]$WithBalance, [switch]$WithJourney, [switch]$AllRoguelite)
if ($WithRoutes -and !$PSBoundParameters.ContainsKey('Report')) { $Report = 'BuildV6' }

if ($WithFlightMeshes -and !$PSBoundParameters.ContainsKey('Report')) { $Report = 'MapV7' }
. (Join-Path $PSScriptRoot 'EditorMcp.ps1') -Port $Port
$automation = 'AutomationTestToolset.AutomationTestToolset'
$staticMesh = 'editor_toolset.toolsets.static_mesh.StaticMeshTools'
foreach ($required in @($automation, $staticMesh)) {
    if ($listing.content[0].text -notlike "*$required*") { throw "Missing editor toolset $required." }
}
$null = Invoke-UeTool $automation 'DiscoverTests' @{}
$tests = @('Roguelite.Weapons.KnifeAndGreatsword')
if ($WithRoutes) { $tests += 'Roguelite.Builds.RouteData' }
if ($WithJourney) { $tests += 'Roguelite.P1.OnboardingContracts' }
$available = (Invoke-UeTool $automation 'ListTests' @{ nameFilter = 'Roguelite.'; tagFilter = ''; limit = 100 }) | ConvertFrom-Json
if ($WithBalance) {
    $balanceTests = @($available.tests | Where-Object { $_ -like 'Roguelite.V8.*' })
    if (!$balanceTests.Count) { throw 'No v8 editor automation tests registered.' }
    $tests += $balanceTests
}
if ($AllRoguelite) {
    $tests = @($available.tests | Where-Object { $_ -like 'Roguelite.*' } | Sort-Object -Unique)
    if (!$tests.Count -or !($tests -like 'Roguelite.Expedition.*')) { throw 'Expedition automation was not discovered.' }
}
foreach ($test in $tests) { if ($test -notin $available.tests) { throw "Editor test missing: $test" } }
$run = (Invoke-UeTool $automation 'RunTests' @{ testNames = $tests }) | ConvertFrom-Json
$results = (Invoke-UeTool $automation 'GetTestResults' @{}) | ConvertFrom-Json
$meshes = foreach ($model in @('Knife', 'Greatsword')) {
    $asset = "/Game/Roguelite/V3/SM_$model.SM_$model"
    $triangles = Invoke-UeTool $staticMesh 'get_triangle_count' @{ mesh = @{refPath = $asset}; lod_index = 0 }
    if ($triangles -le 0) { throw "No triangles returned for $asset." }
    [ordered]@{ asset = $asset; lod0Triangles = $triangles }
}

$proof = [ordered]@{
    checkedAt = Get-Date -Format o; endpoint = $endpoint; protocol = $hello.protocolVersion
    editorProcessId = $owner; commandLine = $editor.CommandLine
    tools = $toolNames; availableTests = $available; run = $run; results = $results; meshes = @($meshes)
}
if ($WithRoutes) {
    $set = 'editor_toolset.toolsets.data_table.DataTableTools'
    $ref = @{ refPath = '/Game/Roguelite/V6/DT_RouteRewards.DT_RouteRewards' }
    $names = @(Invoke-UeTool $set 'list_rows' @{data_table=$ref})
    $rows = (Invoke-UeTool $set 'get_rows' @{data_table=$ref;row_names=$names}) | ConvertFrom-Json -AsHashtable
    $expected = Get-Content -LiteralPath (Join-Path $root 'SourceAssets/V6/RouteRewards.json') -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
    if ($names.Count -ne 12 -or $expected.Count -ne $names.Count) { throw 'Wrong number of route rows' }
    foreach ($row in $expected) {
        $actual = $rows[$row.Name]
        if (!$actual) { throw "Unregistered reward row $($row.Name)" }
        foreach ($key in $row.Keys) {
            if ($key -eq 'Name') { continue }
            $field = $key.Substring(0,1).ToLowerInvariant() + $key.Substring(1)
            if (!$actual.Contains($field)) { throw "Missing $($row.Name).$key" }
            $matches = if ($row[$key] -is [string]) { $row[$key] -ceq $actual[$field] } else { [math]::Abs([double]$row[$key] - [double]$actual[$field]) -lt .0001 }
            if (!$matches) { throw "Editor/authoring mismatch for $($row.Name).$key" }
        }
    }
    $proof.map = Invoke-UeTool 'editor_toolset.toolsets.scene.SceneTools' 'get_current_level' @{}
    $proof.rowNames = $names
    $proof.data = $rows
}
if ($WithFlightMeshes) {
    $modelData = Get-Content -Raw -Encoding utf8 (Join-Path $root 'SourceAssets/V7/FlightMeshes.json') | ConvertFrom-Json -AsHashtable
    $proof.flightMeshes = @(
        foreach ($name in $modelData.meshes.Keys) {
            $ref = "/Game/Roguelite/V7/$name.$name"
            $actual = Invoke-UeTool $staticMesh 'get_triangle_count' @{mesh=@{refPath=$ref}; lod_index=0}
            if ($actual -ne $modelData.meshes[$name].triangles) { throw "Flight mesh triangle count differs from the Blender export for $name." }
            [ordered]@{asset=$ref; triangles=$actual}
        }
    )
    if ($proof.flightMeshes.Count -ne 6) { throw 'Expected both flight creatures and all six parts.' }
    $proof.map = Invoke-UeTool 'editor_toolset.toolsets.scene.SceneTools' 'get_current_level' @{}
}
$outputDir = Join-Path (Join-Path $root 'Saved') $Report
New-Item -ItemType Directory -Path $outputDir -Force | Out-Null
$outputFile = Join-Path $outputDir 'MCP-Editor.json'
$proof | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $outputFile -Encoding UTF8
if ($results.total -ne $tests.Count -or $results.passed -ne $tests.Count -or @($tests | Where-Object { $_ -notin $results.tests.name }).Count) {
    throw "Editor automation failed. See $outputFile."
}
Write-Output "UE editor MCP verified. $($tests -join ', ') passed. Report: $outputFile"
