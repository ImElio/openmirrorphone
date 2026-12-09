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
    [Parameter(Mandatory)][string]$PackagePath,
    [ValidatePattern('^[0-9A-Fa-f]{40}$')][string]$CertificateThumbprint
)

$ErrorActionPreference = 'Stop'
$package = Get-Item -LiteralPath $PackagePath
if ($package.Extension -ne '.msix') { throw 'Expected an MSIX package.' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead($package.FullName)
try {
    $entry = $archive.GetEntry('AppxManifest.xml')
    if (-not $entry) { throw 'AppxManifest.xml is missing from the package.' }
    if ($archive.GetEntry('AppxSignature.p7x')) { throw 'Provide an unsigned development package.' }
    $reader = [IO.StreamReader]::new($entry.Open())
    try { [xml]$manifest = $reader.ReadToEnd() } finally { $reader.Dispose() }
} finally {
    $archive.Dispose()
}

$identity = $manifest.Package.Identity
$publisher = 'CN=OpenMirrorPhone Development'
if ($identity.GetAttribute('Name') -cne 'OpenMirrorPhone.Dev' -or
    $identity.GetAttribute('Publisher') -cne $publisher) {
    throw "Expected development identity OpenMirrorPhone.Dev with Publisher '$publisher'."
}

$kits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
$signTool = Get-ChildItem -LiteralPath $kits -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending |
    ForEach-Object { Join-Path $_.FullName 'x64\signtool.exe' } |
    Where-Object { Test-Path -LiteralPath $_ } |
    Select-Object -First 1
if (-not $signTool) { throw 'SignTool.exe was not found. Install the Windows SDK.' }

if ($CertificateThumbprint) {
    $cert = Get-Item -LiteralPath "Cert:\CurrentUser\My\$CertificateThumbprint"
} else {
    $parameters = @{
        Subject = $publisher
        Type = 'CodeSigningCert'
        CertStoreLocation = 'Cert:\CurrentUser\My'
        KeyAlgorithm = 'RSA'
        KeyLength = 2048
        HashAlgorithm = 'SHA256'
        KeyExportPolicy = 'NonExportable'
        NotAfter = (Get-Date).AddMonths(6)
    }
    $cert = New-SelfSignedCertificate @parameters
}
if ($cert.Subject -cne $publisher -or $cert.Issuer -cne $publisher -or -not $cert.HasPrivateKey) {
    throw 'The certificate must be self-signed, match the package publisher and have a private key.'
}

$output = Join-Path (Split-Path -Parent $PSScriptRoot) 'builds\msix-dev'
$null = New-Item -ItemType Directory -Force -Path $output
$signed = Join-Path $output "OpenMirrorPhone.Dev-$($identity.GetAttribute('Version'))-x64.msix"
$pending = Join-Path $output ("signing-{0}.msix" -f [guid]::NewGuid())
$publicCert = Join-Path $output "OpenMirrorPhone.Dev-$($cert.Thumbprint).cer"
try {
    Copy-Item -LiteralPath $package.FullName -Destination $pending
    & $signTool sign /fd SHA256 /s My /sha1 $cert.Thumbprint $pending | Out-Host
    if ($LASTEXITCODE -ne 0) { throw 'SignTool could not sign the development package.' }
    $null = Export-Certificate -Cert $cert -FilePath $publicCert
    Move-Item -LiteralPath $pending -Destination $signed -Force
} finally {
    if (Test-Path -LiteralPath $pending) { Remove-Item -LiteralPath $pending }
}

[pscustomobject]@{
    Package = $signed
    PublicCertificate = $publicCert
    Thumbprint = $cert.Thumbprint
}
