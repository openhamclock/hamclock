# Install a HamClock Store package made by build_msix.ps1 on this PC to try it, without the Store. test_msix.py
# installs it this way too. First turn on Developer Mode: Settings > System > For developers.
#
#   windows\install_msix_test.ps1 [-Msix HamClock-4.35.100.0.msix]   install it (again); without -Msix, the newest
#                                                                     HamClock-*.msix in windows\dist or next to this
#   windows\install_msix_test.ps1 -Remove                             remove it, with its settings
#
# From a Command Prompt: powershell -ExecutionPolicy Bypass -File install_msix_test.ps1. Remove it before installing
# HamClock from the Store, as both have the same name.

param([string]$Msix, [switch]$Remove)
$ErrorActionPreference = 'Stop'
$dir = "$env:LOCALAPPDATA\HamClock-msix-test"          # Windows runs it from here, so it stays until -Remove

function Uninstall {
    if (Test-Path "$dir\AppxManifest.xml") {
        $name = ([xml](Get-Content -Raw "$dir\AppxManifest.xml")).Package.Identity.Name
        Get-AppxPackage -Name $name | Remove-AppxPackage
    }
    if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
}

if ($Remove) { Uninstall; Write-Host 'Removed HamClock'; return }

$unlock = Get-ItemProperty HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppModelUnlock -ErrorAction Ignore
if ($unlock.AllowDevelopmentWithoutDevLicense -ne 1) {
    throw 'Developer Mode is off. Turn it on in Settings > System > For developers, then run this again.'
}
if (-not $Msix) {
    $Msix = Get-ChildItem "$PSScriptRoot\dist\HamClock-*.msix", "$PSScriptRoot\HamClock-*.msix" -ErrorAction Ignore |
        Sort-Object LastWriteTime | Select-Object -Last 1 -ExpandProperty FullName
    if (-not $Msix) { throw 'No HamClock-*.msix found: give one with -Msix' }
}
Uninstall

# a package is a zip file. not Expand-Archive: started from PowerShell 7, Windows PowerShell gets 7's copy of it,
# which fails there
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::ExtractToDirectory((Resolve-Path $Msix).Path, $dir)
# it stores some characters of file names encoded, + as %2B (msys-stdc++-6.dll), which Windows decodes when it
# installs from the Store
Get-ChildItem -LiteralPath $dir -Recurse -File | Where-Object Name -match '%[0-9A-Fa-f]{2}' | ForEach-Object {
    Rename-Item -LiteralPath $_.FullName ([Uri]::UnescapeDataString($_.Name))
}
# these belong to the packed file, not to an unpacked folder
foreach ($f in 'AppxBlockMap.xml', '[Content_Types].xml', 'AppxSignature.p7x') {
    Remove-Item -LiteralPath "$dir\$f" -Force -ErrorAction Ignore
}
Add-AppxPackage -Register "$dir\AppxManifest.xml"
Write-Host "Installed $(Split-Path -Leaf $Msix): HamClock and HamClock Settings are in the Start menu"
