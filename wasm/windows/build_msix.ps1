# Build the Microsoft Store package from wasm\dist\ (made by wasm/build_all.sh), on Windows:
#
#   wasm\windows\build_msix.ps1 -Version 4.35.0     # makes wasm\build\HamClock-4.35.0.msix
#
# It holds the launcher, Python and tkinter, packed by PyInstaller, so users need nothing else.
# The package isn't signed: the Store signs it. Windows won't install it from anywhere else.
#
# Needs Python 3 with tkinter and "pip install pyinstaller", and makeappx.exe from the Windows SDK.
# -Identity, -Publisher, -PublisherName and -DisplayName must be exactly what Partner Center shows
# under Product identity; the defaults only do for a test build.

param(
    [Parameter(Mandatory)][ValidatePattern('^[1-9]\d*\.\d+\.\d+$')][string]$Version,
    [string]$Identity = 'HamClock.Test',
    [string]$Publisher = 'CN=HamClock Test',
    [string]$PublisherName = 'HamClock Test',
    [string]$DisplayName = 'HamClock',
    [string]$MakeAppx = (Get-Item "${env:ProgramFiles(x86)}\Windows Kits\10\bin\10.*\x64\makeappx.exe" -ErrorAction Ignore |
        Sort-Object { [version]$_.Directory.Parent.Name } | Select-Object -Last 1)
)
$ErrorActionPreference = 'Stop'

$wasm = Split-Path $PSScriptRoot
$dist = "$wasm\dist"
$work = "$wasm\build\msix"
$app = "$work\HamClock"
$out = "$wasm\build\HamClock-$Version.msix"

if (-not $MakeAppx) { throw 'makeappx.exe not found: install the Windows SDK' }
$sizes = @(Get-ChildItem "$dist\*\hamclock.wasm" | ForEach-Object { $_.Directory })
if (-not $sizes) { throw "$dist has no build: run wasm/build_all.sh first" }

if (Test-Path $work) { Remove-Item -Recurse -Force $work }
New-Item -ItemType Directory $work | Out-Null
[IO.File]::WriteAllText("$work\VERSION", $Version)      # shown in the launcher's About box

# --hidden-import devserver packs the modules devserver.py uses: the launcher runs it by path
$data = @('--add-data', "$work\VERSION;.") + @($sizes | ForEach-Object { '--add-data', "$($_.FullName);$($_.Name)" })
python -m PyInstaller --noconfirm --onedir --windowed --name HamClock --icon "$PSScriptRoot\hamclock.ico" `
    --python-option 'X utf8' --paths $sizes[0].FullName --hidden-import devserver `
    --distpath $work --workpath "$work\pyinstaller" --specpath $work @data "$dist\launcher.py"
if ($LASTEXITCODE) { throw 'PyInstaller failed' }

$manifest = [IO.File]::ReadAllText("$PSScriptRoot\AppxManifest.xml")
$values = @{ IDENTITY = $Identity; PUBLISHER = $Publisher; PUBLISHER_NAME = $PublisherName
             DISPLAY_NAME = $DisplayName; VERSION = "$Version.0" }       # the Store wants the last part 0
foreach ($k in $values.Keys) { $manifest = $manifest.Replace("@$k@", [Security.SecurityElement]::Escape($values[$k])) }
[IO.File]::WriteAllText("$app\AppxManifest.xml", $manifest)
Copy-Item "$PSScriptRoot\*.png" $app

& $MakeAppx pack /o /h SHA256 /d $app /p $out
if ($LASTEXITCODE) { throw 'makeappx failed' }
Write-Host "Built $out"
