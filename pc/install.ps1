# Install a built Digamma into VODKA. Run with -WhatIf to check without writing.
[CmdletBinding(SupportsShouldProcess)]
param(
    [string]$Source = (Join-Path $PSScriptRoot '..\build\pc'),
    [string]$Destination = (Join-Path $env:LOCALAPPDATA 'VODKA\mods'),
    [switch]$Update
)

$ErrorActionPreference = 'Stop'
$Source = (Get-Item -LiteralPath $Source).FullName
$Destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Destination).TrimEnd('\')
$vodka = Split-Path -Parent $Destination
if ((Split-Path -Leaf $Destination) -ne 'mods' -or
    !(Test-Path -LiteralPath (Join-Path $vodka 'vodka.exe') -PathType Leaf)) {
    throw 'Specify -Destination as the mods folder beside vodka.exe.'
}
if (Get-Process -Name vodka -ErrorAction SilentlyContinue) {
    throw 'Close the game before installing Digamma.'
}
foreach ($folder in @($Destination, $env:LARP_MODS_DIR)) {
    if (!$folder) { continue }
    foreach ($mod in 'larp_phone_web', 'tekila-phone-apps', 'tekila_phone_apps') {
        foreach ($ext in 'dll', 'asi') {
            $other = Join-Path $folder "$mod.$ext"
            if (Test-Path -LiteralPath $other -PathType Leaf) {
                throw "Disable the competing phone mod before installing Digamma ($other)."
            }
        }
    }
}

# Only these files belong to the installer. Never copy a ROM, save or configuration.
$required = @('Digamma.dll', 'Digamma\Player.dll', 'Digamma\Digamma.exe')
$optional = @('Digamma\README.md', 'Digamma\LICENSE', 'Digamma\NOTICE.txt')
foreach ($core in 'sameboy', 'mgba', 'mesen', 'bsnes', 'genesis_plus_gx') {
    $optional += "Digamma\cores\$($core)_libretro.dll"
}
# The source artwork supplies the names. The build folder may contain custom skins.
$bundled = Join-Path $PSScriptRoot 'skins'
$skins = @()
if (Test-Path -LiteralPath $bundled -PathType Container) {
    foreach ($png in Get-ChildItem -LiteralPath $bundled -File) {
        if ($png.Extension -eq '.png' -and !($png.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            $skins += "Digamma\skins\$($png.Name)"
        }
    }
}
$directories = @('Digamma', 'Digamma\cores', 'Digamma\saves', 'Digamma\system', 'Digamma\roms', 'Digamma\skins')
foreach ($system in 'GB', 'GBC', 'GBA', 'NES', 'SNES', 'Genesis') {
    $directories += "Digamma\roms\$system"
}

# Check the entire plan before making any changes.
foreach ($dir in (@('.') + $directories)) {
    $path = Join-Path $Destination $dir
    if (Test-Path -LiteralPath $path) {
        $item = Get-Item -LiteralPath $path -Force
        if (!$item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Expected a regular directory at $path."
        }
    }
}
$changes = foreach ($file in ($required + $optional + $skins)) {
    $from = Join-Path $Source $file
    $to = Join-Path $Destination $file
    if (!(Test-Path -LiteralPath $from -PathType Leaf)) {
        if ($file -in $required) { throw "Missing build output $from." }
        continue
    }
    $exists = Test-Path -LiteralPath $to
    if ($exists) {
        $item = Get-Item -LiteralPath $to -Force
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Expected a regular file at $to."
        }
        if ((Get-FileHash -LiteralPath $from).Hash -eq (Get-FileHash -LiteralPath $to).Hash) { continue }
        if ($file -in $skins) {
            Write-Warning "Keeping the customized skin at $to."
            continue
        }
        if (!$Update) { throw "Different file at $to. Use -Update to back it up and replace it." }
    }
    [pscustomobject]@{ File = $file; From = $from; To = $to; Replace = $exists }
}

if (!$PSCmdlet.ShouldProcess($Destination, 'Install Digamma and back up any replaced files')) { return }
foreach ($dir in $directories) {
    [void][IO.Directory]::CreateDirectory((Join-Path $Destination $dir))
}
$backup = Join-Path $vodka ("Digamma-backup-" + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
foreach ($entry in $changes) {
    if (!$entry.Replace) {
        [IO.File]::Copy($entry.From, $entry.To, $false)
        continue
    }
    $original = Join-Path $backup $entry.File
    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $original))
    $staged = Join-Path $backup ([IO.Path]::GetRandomFileName())
    [IO.File]::Copy($entry.From, $staged, $false)
    [IO.File]::Replace($staged, $entry.To, $original)
    Write-Output "Backed up $original"
}
Write-Output "Digamma is installed. ROM folders are under $Destination\Digamma\roms."
