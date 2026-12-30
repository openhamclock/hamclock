; HamClock-Setup.exe, made by build.sh from build\app. it installs HamClock just for the user who runs it, so
; no administrator rights are needed.

Target amd64-unicode                    ; the only kind MSYS2's makensis can make
!include MUI2.nsh
!include WinVer.nsh
!include x64.nsh
!include build\version.nsh

!define APPSRC    "build\app"
!define UNKEY     "Software\Microsoft\Windows\CurrentVersion\Uninstall\HamClock"
!define RUNKEY    "Software\Microsoft\Windows\CurrentVersion\Run"

Name "HamClock"
OutFile "dist\HamClock-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\HamClock"
RequestExecutionLevel user
ManifestDPIAware true
SetCompressor zlib                      ; virus scanners can look inside this more easily than solid lzma
BrandingText "HamClock ${VERSION} for Windows"

VIProductVersion "${VERSION_NUMBERS}"
VIFileVersion "${VERSION_NUMBERS}"
VIAddVersionKey "ProductName" "HamClock"
VIAddVersionKey "CompanyName" "Open HamClock"
VIAddVersionKey "FileDescription" "HamClock Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "MIT License"

!define MUI_ICON "..\wasm\windows\hamclock.ico"
!define MUI_UNICON "..\wasm\windows\hamclock.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "installer.bmp"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Install HamClock"
!define MUI_WELCOMEPAGE_TEXT "This will install HamClock ${VERSION} on this PC.$\r$\n$\r$\nIt is only for your Windows account, so it doesn't need administrator rights. If HamClock is running it will be closed first.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_TITLE "HamClock is installed"
!define MUI_FINISHPAGE_TEXT_LARGE
!define MUI_FINISHPAGE_TEXT "Start HamClock from your desktop or the Start menu. The first time, enter your call sign and location, then click Done.$\r$\n$\r$\nTo change the screen size, use HamClock Settings in the Start menu."
!define MUI_FINISHPAGE_RUN "$INSTDIR\HamClock.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Start HamClock now"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\README.txt"
!define MUI_FINISHPAGE_SHOWREADME_TEXT "Show the README"
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_HEADER_TEXT "Privacy"
!define MUI_PAGE_HEADER_SUBTEXT "What HamClock sends over the internet."
!define MUI_LICENSEPAGE_TEXT_TOP "Press Page Down to see the rest."
!define MUI_LICENSEPAGE_TEXT_BOTTOM "Click Install to start."
!define MUI_LICENSEPAGE_BUTTON "&Install"
!insertmacro MUI_PAGE_LICENSE "build\PRIVACY.txt"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
    ${IfNot} ${AtLeastWin10}
    ${OrIfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "HamClock needs 64-bit Windows 10 or later." /SD IDOK
        Abort
    ${EndIf}
FunctionEnd

Section "HamClock"
    SetShellVarContext current

    ; an older copy might be running
    IfFileExists "$INSTDIR\HamClock.exe" 0 +2
        ExecWait '"$INSTDIR\HamClock.exe" --quit'

    SetOutPath "$INSTDIR"
    File "${APPSRC}\HamClock.exe"
    File "${APPSRC}\README.txt"
    SetOutPath "$INSTDIR\engine\etc"
    File "${APPSRC}\engine\etc\fstab"
    SetOutPath "$INSTDIR\engine\usr\bin"
    File "${APPSRC}\engine\usr\bin\hamclock-web-800x480.exe"
    File "${APPSRC}\engine\usr\bin\hamclock-web-1600x960.exe"
    File "${APPSRC}\engine\usr\bin\hamclock-web-2400x1440.exe"
    File "${APPSRC}\engine\usr\bin\hamclock-web-3200x1920.exe"
    File "${APPSRC}\engine\usr\bin\msys-2.0.dll"
    File "${APPSRC}\engine\usr\bin\msys-stdc++-6.dll"
    File "${APPSRC}\engine\usr\bin\msys-gcc_s-seh-1.dll"
    File "${APPSRC}\engine\usr\bin\sh.exe"
    SetOutPath "$INSTDIR\licenses"
    File "${APPSRC}\licenses\README.txt"
    File "${APPSRC}\licenses\HamClock-LICENSE.txt"
    File "${APPSRC}\licenses\msys2-runtime-LICENSE.txt"
    File "${APPSRC}\licenses\GPL-3.txt"
    File "${APPSRC}\licenses\LGPL-3.txt"
    File "${APPSRC}\licenses\GCC-runtime-exception.txt"
    File "${APPSRC}\licenses\dash-LICENSE.txt"

    ; shortcuts start in the program folder
    SetOutPath "$INSTDIR"
    CreateShortcut "$DESKTOP\HamClock.lnk" "$INSTDIR\HamClock.exe"
    CreateDirectory "$SMPROGRAMS\HamClock"
    CreateShortcut "$SMPROGRAMS\HamClock\HamClock.lnk" "$INSTDIR\HamClock.exe"
    CreateShortcut "$SMPROGRAMS\HamClock\HamClock Settings.lnk" "$INSTDIR\HamClock.exe" "--settings"
    ; refresh Explorer's icon cache on upgrade without restarting explorer.exe
    System::Call 'shell32::SHChangeNotify(i 0x2000, i 5, w "$INSTDIR\HamClock.exe", p 0)'
    System::Call 'shell32::SHChangeNotify(i 0x2000, i 5, w "$DESKTOP\HamClock.lnk", p 0)'
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'

    WriteUninstaller "$INSTDIR\uninstall.exe"
    WriteRegStr HKCU "${UNKEY}" "DisplayName" "HamClock"
    WriteRegStr HKCU "${UNKEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNKEY}" "Publisher" "Open HamClock"
    WriteRegStr HKCU "${UNKEY}" "DisplayIcon" "$INSTDIR\HamClock.exe"
    WriteRegStr HKCU "${UNKEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKCU "${UNKEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
    WriteRegDWORD HKCU "${UNKEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNKEY}" "NoRepair" 1
    SectionGetSize 0 $0
    WriteRegDWORD HKCU "${UNKEY}" "EstimatedSize" $0
SectionEnd

Section "Uninstall"
    SetShellVarContext current
    ExecWait '"$INSTDIR\HamClock.exe" --quit'

    ; only what was installed
    Delete "$DESKTOP\HamClock.lnk"
    System::Call 'shell32::SHChangeNotify(i 4, i 5, w "$DESKTOP\HamClock.lnk", p 0)'     ; have the desktop show it's gone
    Delete "$SMPROGRAMS\HamClock\HamClock.lnk"
    Delete "$SMPROGRAMS\HamClock\HamClock Settings.lnk"
    RMDir "$SMPROGRAMS\HamClock"
    Delete "$INSTDIR\engine\usr\bin\hamclock-web.exe"          ; made by HamClock.exe
    Delete "$INSTDIR\engine\usr\bin\hamclock-web-800x480.exe"
    Delete "$INSTDIR\engine\usr\bin\hamclock-web-1600x960.exe"
    Delete "$INSTDIR\engine\usr\bin\hamclock-web-2400x1440.exe"
    Delete "$INSTDIR\engine\usr\bin\hamclock-web-3200x1920.exe"
    Delete "$INSTDIR\engine\usr\bin\msys-2.0.dll"
    Delete "$INSTDIR\engine\usr\bin\msys-stdc++-6.dll"
    Delete "$INSTDIR\engine\usr\bin\msys-gcc_s-seh-1.dll"
    Delete "$INSTDIR\engine\usr\bin\sh.exe"
    Delete "$INSTDIR\engine\etc\fstab"
    RMDir "$INSTDIR\engine\usr\bin"
    RMDir "$INSTDIR\engine\usr"
    RMDir "$INSTDIR\engine\etc"
    RMDir "$INSTDIR\engine"
    Delete "$INSTDIR\licenses\*.txt"
    RMDir "$INSTDIR\licenses"
    Delete "$INSTDIR\README.txt"
    Delete "$INSTDIR\HamClock.exe"
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"
    DeleteRegValue HKCU "${RUNKEY}" "HamClock"
    DeleteRegKey HKCU "${UNKEY}"

    MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Also delete your HamClock setup, such as your call sign, location and options?" /SD IDNO IDNO keep
        RMDir /r "$LOCALAPPDATA\HamClock"
    keep:
SectionEnd
