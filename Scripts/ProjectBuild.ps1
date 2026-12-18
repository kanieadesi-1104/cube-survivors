# Shared by the editor and the two Windows build stages. All outputs stay in this checkout.
function Get-CubeBuildContext {
    param([string]$EngineRoot)

    $root = (Get-Item -LiteralPath (Split-Path -Parent $PSScriptRoot)).FullName
    $project = (Get-Item -LiteralPath (Join-Path $root 'UE5_RogueliteDemo.uproject')).FullName
    $version = (Get-Content -Raw -LiteralPath $project | ConvertFrom-Json).EngineAssociation
    if ($version -ne '5.8') { throw "Expected the 5.8 project, got $version" }
    if (!$EngineRoot) { $EngineRoot = $env:UE_ENGINE_ROOT }
    if (!$EngineRoot) {
        $key = "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$version"
        $EngineRoot = (Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue).InstalledDirectory
    }
    if (!$EngineRoot) { throw 'Pass -EngineRoot pointing at the local UE 5.8 installation.' }
    $engine = (Get-Item -LiteralPath $EngineRoot).FullName
    $build = Get-Content -Raw -LiteralPath (Join-Path $engine 'Engine/Build/Build.version') | ConvertFrom-Json
    if ("$($build.MajorVersion).$($build.MinorVersion)" -ne $version) { throw "Engine mismatch in $engine" }
    [pscustomobject]@{
        Root = $root
        Project = $project
        Engine = $engine
        Version = "$version.$($build.PatchVersion)-$($build.Changelist)"
        Build = (Get-Item -LiteralPath (Join-Path $engine 'Engine/Build/BatchFiles/Build.bat')).FullName
        UAT = (Get-Item -LiteralPath (Join-Path $engine 'Engine/Build/BatchFiles/RunUAT.bat')).FullName
        Editor = (Get-Item -LiteralPath (Join-Path $engine 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe')).FullName
    }
}

function New-CubeBuildReport {
    param([string]$Root, [string]$Kind)
    $report = Join-Path $Root ("Saved/Validation/{0}-{1}-{2}" -f $Kind,(Get-Date -Format 'yyyyMMdd-HHmmss-fff'),$PID)
    (New-Item -ItemType Directory -Path $report).FullName
}

function Get-CubeArtifact {
    param([string]$Root, [string]$File)
    $item = Get-Item -LiteralPath $File
    [ordered]@{
        name = $item.FullName.Substring($Root.Length + 1).Replace('\','/')
        bytes = $item.Length
        sha256 = (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    }
}

function Write-CubeBuildReport {
    param($Context, [string]$Configuration, [string]$Folder, [string]$Root, [string[]]$Files)
    $commit = if ((Get-Command git -ErrorAction SilentlyContinue) -and (Test-Path -LiteralPath (Join-Path $Context.Root '.git'))) {
        git -C $Context.Root rev-parse HEAD
    }
    [ordered]@{
        builtAt = Get-Date -Format o
        project = $Context.Project
        engine = $Context.Version
        installation = $Context.Engine
        machine = [Environment]::MachineName
        platform = 'Win64'
        configuration = $Configuration
        commit = $commit
        changes = @(if ($commit) { git -C $Context.Root status --porcelain -- Source Content Config Scripts Build/Windows/Application.ico LaunchDemo.cmd UE5_RogueliteDemo.uproject docs/play.md docs/builds.md docs/exploration.md docs/enemies.md })
        output = $Root
        artifacts = @(foreach ($file in $Files) { Get-CubeArtifact $Root $file })
    } | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 -LiteralPath (Join-Path $Folder 'Build.json')
    Write-Host "Build report: $Folder"
}
