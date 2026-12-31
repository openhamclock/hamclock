# Pack what build.sh built, windows\build\app\, as an MSI, on Windows:
#
#   windows\build_msi.ps1       # makes windows\dist\HamClock-Setup.msi
#
# Needs WiX Toolset 3.14, which GitHub's Windows runners have. Its version is the first three numbers of build.sh's
# VERSION_NUMBERS: 4.35b07 is 4.35.7 and 4.35.0 is 4.35.100.

$ErrorActionPreference = 'Stop'
if (-not $env:WIX) { throw 'WiX Toolset 3 not found' }
Push-Location $PSScriptRoot
try {
    $version = (Get-Item build\app\HamClock.exe).VersionInfo.FileVersionRaw.ToString(3)
    New-Item -ItemType Directory -Force dist | Out-Null

    # WiX shows only RTF
    $text = [IO.File]::ReadAllText("$PSScriptRoot\PRIVACY.txt") -replace '([\\{}])', '\$1' -replace '\r?\n', "\par`r`n"
    [IO.File]::WriteAllText("$PSScriptRoot\build\PRIVACY.rtf", "{\rtf1\ansi{\fonttbl{\f0 Segoe UI;}}\f0\fs18 $text}")

    & "${env:WIX}bin\candle.exe" -nologo -arch x64 "-dApp=build\app" "-dVersion=$version" -o build\installer.wixobj installer.wxs
    if ($LASTEXITCODE) { throw 'candle failed' }
    # these two only warn about installing for one user, and about replacing the same version, both on purpose
    & "${env:WIX}bin\light.exe" -nologo -sice:ICE91 -sice:ICE61 -spdb -ext WixUIExtension -cultures:en-us -loc msi_text.wxl -o dist\HamClock-Setup.msi build\installer.wixobj
    if ($LASTEXITCODE) { throw 'light failed' }
    Write-Host "Built windows\dist\HamClock-Setup.msi, $version"
} finally {
    Pop-Location
}
