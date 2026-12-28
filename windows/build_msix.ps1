# Pack what build.sh built, windows\build\app\, as a Microsoft Store package, on Windows:
#
#   windows\build_msix.ps1      # makes windows\dist\HamClock-<version>.msix, e.g. HamClock-4.35.100.0.msix
#
# The same program the installer installs, in a package. It isn't signed: the Store signs it, and Windows
# won't install it from anywhere else. Needs makeappx.exe from the Windows SDK. -Identity, -Publisher,
# -PublisherName and -DisplayName must be exactly what Partner Center shows under Product identity; the
# defaults only do for a test build.
#
# The version is build.sh's, with the last part 0 as the Store wants: 4.35b07 is 4.35.7.0, 4.35.0 is
# 4.35.100.0 and 4.35.1 is 4.35.101.0, so a release comes after its betas.

param(
    [string]$Identity = 'HamClock.Test',
    [string]$Publisher = 'CN=HamClock Test',
    [string]$PublisherName = 'HamClock Test',
    [string]$DisplayName = 'HamClock',
    [string]$MakeAppx = (Get-Item "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\makeappx.exe" -ErrorAction Ignore |
        Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1)
)
$ErrorActionPreference = 'Stop'

$built = "$PSScriptRoot\build\app"
$app = "$PSScriptRoot\build\msix"
if (-not $MakeAppx) { throw 'makeappx.exe not found: install the Windows SDK' }
foreach ($size in '800x480', '1600x960', '2400x1440', '3200x1920') {
    if (-not (Test-Path "$built\engine\usr\bin\hamclock-web-$size.exe")) {
        throw "no $size in $built`: run windows/build.sh"
    }
}

$numbers = (Select-String -Path "$PSScriptRoot\build\version.nsh" `
    -Pattern 'VERSION_NUMBERS "(\d+)\.(\d+)\.(\d+)\.(\d+)"').Matches[0].Groups
$third = [int]$numbers[3].Value
if ($third -eq 100) { $third += [int]$numbers[4].Value }      # a release: 100 plus its patch number
$Version = "$($numbers[1].Value).$($numbers[2].Value).$third.0"
$out = "$PSScriptRoot\dist\HamClock-$Version.msix"

if (Test-Path $app) { Remove-Item -Recurse -Force $app }
Copy-Item -Recurse $built $app
Remove-Item -Force -ErrorAction Ignore "$app\engine\usr\bin\hamclock-web.exe"     # the launcher's copy, if it ran

$manifest = [IO.File]::ReadAllText("$PSScriptRoot\AppxManifest.xml")
$values = @{ IDENTITY = $Identity; PUBLISHER = $Publisher; PUBLISHER_NAME = $PublisherName
             DISPLAY_NAME = $DisplayName; VERSION = $Version }
foreach ($k in $values.Keys) { $manifest = $manifest.Replace("@$k@", [Security.SecurityElement]::Escape($values[$k])) }
[IO.File]::WriteAllText("$app\AppxManifest.xml", $manifest)
Copy-Item "$PSScriptRoot\..\wasm\windows\*.png" $app                # the same tiles as the browser version's package

New-Item -ItemType Directory -Force "$PSScriptRoot\dist" | Out-Null
& $MakeAppx pack /o /h SHA256 /d $app /p $out
if ($LASTEXITCODE) { throw 'makeappx failed' }
Write-Host "Built $out"
