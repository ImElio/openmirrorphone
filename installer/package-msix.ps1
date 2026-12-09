# OpenMirrorPhone, a screen mirroring receiver for Windows and its Android companion
# Copyright (c) 2026 ImElio and contributors
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 3,
# as published by the Free Software Foundation.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see <https://www.gnu.org/licenses/>.

[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9][A-Za-z0-9.-]{2,49}$')][string]$IdentityName,
    [Parameter(Mandatory)][string]$Publisher,
    [Parameter(Mandatory)][string]$PublisherDisplayName,
    [string]$ReleaseNotesPath,
    [ValidatePattern('^[0-9]{1,5}\.[0-9]{1,5}\.[0-9]{1,5}\.0$')][string]$PackageVersion
)

$ErrorActionPreference = 'Stop'
if ($PackageVersion) {
    $parsedVersion = [version]$PackageVersion
    if ($parsedVersion.Major -gt 65535 -or $parsedVersion.Minor -gt 65535 -or $parsedVersion.Build -gt 65535) {
        throw 'PackageVersion components must be in the range 0 to 65535.'
    }
}
$root = Split-Path -Parent $PSScriptRoot
$windowsKits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
$sdk = Get-ChildItem -LiteralPath $windowsKits -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending |
    ForEach-Object { Join-Path $_.FullName 'x64\makeappx.exe' } |
    Where-Object { Test-Path -LiteralPath $_ } |
    Select-Object -First 1
if (-not $sdk) { throw 'MakeAppx.exe was not found. Install the Windows SDK.' }

$bash = 'C:\msys64\usr\bin\bash.exe'
$previousSystem = $env:MSYSTEM
$previousInherit = $env:CHERE_INVOKING
Push-Location -LiteralPath $root
try {
    $env:MSYSTEM = 'UCRT64'
    $env:CHERE_INVOKING = '1'
    & $bash -lc 'bash ./package.sh --store-payload'
    if ($LASTEXITCODE -ne 0) { throw 'Could not build the Store payload.' }
} finally {
    $env:MSYSTEM = $previousSystem
    $env:CHERE_INVOKING = $previousInherit
    Pop-Location
}

$payload = Join-Path $root 'builds\store-dist'
$app = Get-Item -LiteralPath (Join-Path $payload 'OpenMirrorPhone.exe')
$version = $app.VersionInfo.ProductVersion
if ($version -notmatch '^\d+\.\d+\.\d+$') { throw "Unexpected executable version: $version" }
$manifestVersion = "$version.0"
if ($PackageVersion) { $manifestVersion = $parsedVersion.ToString() }

$work = Join-Path $root 'builds\msix'
$assets = Join-Path $work 'Assets'
$output = Join-Path $root 'builds\release'
$null = New-Item -ItemType Directory -Force -Path $assets, $output

[xml]$manifest = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot 'AppxManifest.xml')
$manifest.Package.Identity.SetAttribute('Name', $IdentityName)
$manifest.Package.Identity.SetAttribute('Publisher', $Publisher)
$manifest.Package.Identity.SetAttribute('Version', $manifestVersion)
$manifest.Package.Properties.PublisherDisplayName = $PublisherDisplayName
$manifestPath = Join-Path $work 'AppxManifest.xml'
$manifest.Save($manifestPath)

Add-Type -AssemblyName System.Drawing
$icon = [Drawing.Image]::FromFile((Join-Path $root 'assets\icons\icon_1024.png'))
$logos = [ordered]@{'StoreLogo.png' = 50; 'Square44x44Logo.png' = 44; 'Square150x150Logo.png' = 150}
try {
    foreach ($logo in $logos.GetEnumerator()) {
        $image = New-Object Drawing.Bitmap($logo.Value, $logo.Value)
        $graphics = [Drawing.Graphics]::FromImage($image)
        try {
            $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
            $graphics.DrawImage($icon, 0, 0, $logo.Value, $logo.Value)
            $image.Save((Join-Path $assets $logo.Key), [Drawing.Imaging.ImageFormat]::Png)
        } finally {
            $graphics.Dispose()
            $image.Dispose()
        }
    }
} finally {
    $icon.Dispose()
}

$mapping = Join-Path $work 'mapping.txt'
$entries = @('[Files]', ('"{0}" "AppxManifest.xml"' -f $manifestPath),
    ('"{0}" "OpenMirrorPhone-LICENSE.txt"' -f (Join-Path $root 'LICENSE')))
$entries += Get-ChildItem -LiteralPath $payload -File | Sort-Object Name |
    ForEach-Object { '"{0}" "{1}"' -f $_.FullName, $_.Name }
$entries += $logos.Keys | ForEach-Object { '"{0}" "Assets\{1}"' -f (Join-Path $assets $_), $_ }
$notes = $null
if ($ReleaseNotesPath) {
    $notes = Get-Item -LiteralPath $ReleaseNotesPath
    if ($notes.PSIsContainer) { throw 'ReleaseNotesPath must point to a text file.' }
} else {
    $defaultNotes = Join-Path $PSScriptRoot "store-notes\$version.txt"
    if (Test-Path -LiteralPath $defaultNotes -PathType Leaf) { $notes = Get-Item -LiteralPath $defaultNotes }
}
if ($notes) { $entries += '"{0}" "StoreReleaseNotes.txt"' -f $notes.FullName }
$entries | Set-Content -LiteralPath $mapping -Encoding Unicode

$fileVersion = if ($PackageVersion) { $manifestVersion } else { $version }
$file = Join-Path $output "OpenMirrorPhone-$fileVersion-$IdentityName-x64.msix"
& $sdk pack /f $mapping /p $file /o
if ($LASTEXITCODE -ne 0) { throw 'MakeAppx could not create the MSIX.' }
Get-Item -LiteralPath $file
