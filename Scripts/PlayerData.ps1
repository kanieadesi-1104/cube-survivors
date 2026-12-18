# Transfer only the player's settings and complete slot pairs, never validation output,
# crash reports, caches or a stale half of a different generation.
function Copy-CubePlayerData {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory)][string]$SourceSaved,
        [Parameter(Mandatory)][string]$DestinationSaved
    )
    $ErrorActionPreference = 'Stop'
    $source = [IO.Path]::GetFullPath($SourceSaved)
    $target = [IO.Path]::GetFullPath($DestinationSaved)
    if ($source -eq $target -or !(Test-Path -LiteralPath $source -PathType Container)) { return }
    $groups = [ordered]@{Preferences = @('Config/Windows/GameUserSettings.ini')}
    foreach ($index in 1..3) {
        $groups["Slot$index"] = @("SaveGames/Survey/Slot$index-A.sav","SaveGames/Survey/Slot$index-B.sav")
    }
    $transfers = @()
    foreach ($group in $groups.Keys) {
        $available = @()
        $hasTarget = $false
        foreach ($name in $groups[$group]) {
            foreach ($basePath in @($source,$target)) {
                $path = $basePath
                foreach ($component in @('') + $name.Split('/')) {
                    if ($component) { $path = Join-Path $path $component }
                    if (!(Test-Path -LiteralPath $path)) { break }
                    if ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
                        throw "Cannot transfer a linked profile path: $path"
                    }
                }
            }
            $old = Join-Path $source $name
            $new = Join-Path $target $name
            if (Test-Path -LiteralPath $new) { $hasTarget = $true }
            if (Test-Path -LiteralPath $old -PathType Leaf) {
                $available += [pscustomobject]@{Name=$name; From=$old; To=$new}
            }
        }
        if (!$available.Count) { continue }
        if ($hasTarget) {
            Write-Host "Kept existing $group. Previous files remain in the previous installation."
        } else { $transfers += $available }
    }
    foreach ($file in $transfers) {
        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file.To))
        $temp = $file.To + '.' + [guid]::NewGuid().ToString('N') + '.tmp'
        [IO.File]::Copy($file.From,$temp,$false)
        if ((Get-FileHash -LiteralPath $file.From).Hash -ne (Get-FileHash -LiteralPath $temp).Hash) {
            throw "Player data transfer verification failed: $($file.Name)"
        }
        [IO.File]::SetAttributes($temp,[IO.FileAttributes]::Normal)
        [IO.File]::Move($temp,$file.To)
        Write-Host "Preserved $($file.Name)"
    }
}
