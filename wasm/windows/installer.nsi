; Windows setup wizard for the browser (WebAssembly) build. Build it with build_installer.sh, which
; defines VERSION, DIST, PYTHON_SETUP and OUTFILE.
; Everything is per user, so it never asks for administrator rights.

Unicode true
!include MUI2.nsh
!include LogicLib.nsh
!include WinVer.nsh
!include x64.nsh

!define APP "HamClock"
!define PY_TAG "3.14"       ; must match PYTHON_VERSION in build_installer.sh
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\HamClockWasm"

Name "${APP}"
OutFile "${OUTFILE}"
RequestExecutionLevel user
ManifestDPIAware true
SetCompressor /SOLID lzma
InstallDir "$LOCALAPPDATA\Programs\HamClock"
InstallDirRegKey HKCU "${UNINST_KEY}" "InstallLocation"

Var Python      ; python.exe that has tkinter, or empty
Var PythonW     ; its pythonw.exe, which opens no console window

!define MUI_ICON "hamclock.ico"
!define MUI_UNICON "hamclock.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEFINISHPAGE_BITMAP "${NSISDIR}/Contrib/Graphics/Wizard/win.bmp"
!define MUI_WELCOMEPAGE_TEXT "Setup will install HamClock ${VERSION}, which runs in your web browser, and put a shortcut on your desktop.$\r$\n$\r$\nHamClock needs Python ${PY_TAG} with tkinter. If you don't have it, Setup installs it for you with the official installer from python.org.$\r$\n$\r$\nClick Next to continue."
!define MUI_FINISHPAGE_RUN
!define MUI_FINISHPAGE_RUN_TEXT "Start the HamClock launcher"
!define MUI_FINISHPAGE_RUN_FUNCTION StartLauncher

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "../../LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
    ${IfNot} ${RunningX64}
    ${OrIfNot} ${AtLeastWin10}
        MessageBox MB_ICONSTOP|MB_OK "HamClock needs 64-bit Windows 10 or later." /SD IDOK
        Abort
    ${EndIf}
    SetRegView 64           ; where 64-bit Python registers itself for all users
FunctionEnd

Function StartLauncher
    ExecShell "open" "$DESKTOP\${APP}.lnk"
FunctionEnd

!macro TryPython ROOT
    ${If} $Python == ""
        ReadRegStr $0 ${ROOT} "Software\Python\PythonCore\${PY_TAG}\InstallPath" "ExecutablePath"
        ReadRegStr $PythonW ${ROOT} "Software\Python\PythonCore\${PY_TAG}\InstallPath" "WindowedExecutablePath"
        ${If} ${FileExists} "$0"
        ${AndIf} ${FileExists} "$PythonW"
            nsExec::Exec '"$0" -c "import tkinter"'
            Pop $1
            ${If} $1 == "0"
                StrCpy $Python $0
            ${EndIf}
        ${EndIf}
    ${EndIf}
!macroend

Function FindPython
    StrCpy $Python ""
    !insertmacro TryPython HKCU
    !insertmacro TryPython HKLM
FunctionEnd

Section
    ; Python first: if it fails, nothing of HamClock has been installed yet
    Call FindPython
    ${If} $Python == ""
        DetailPrint "Installing Python with tkinter..."
        InitPluginsDir
        File "/oname=$PLUGINSDIR\python-setup.exe" "${PYTHON_SETUP}"
        StrCpy $2 "/passive"
        ${If} ${Silent}
            StrCpy $2 "/quiet"
        ${EndIf}
        ; the py launcher is left out: it installs for all users by default, which needs an administrator
        ExecWait '"$PLUGINSDIR\python-setup.exe" $2 InstallAllUsers=0 Include_tcltk=1 Include_launcher=0 Include_test=0' $3
        DetailPrint "The Python installer finished with code $3"
        Call FindPython
        ${If} $Python == ""
            MessageBox MB_ICONSTOP|MB_OK "Python ${PY_TAG} with tkinter could not be installed (code $3), so HamClock was not installed.$\r$\n$\r$\nIf you already have Python ${PY_TAG}, open Settings > Apps, choose Modify on it, turn on tcl/tk, then run this Setup again." /SD IDOK
            Abort "Python could not be installed."
        ${EndIf}
    ${EndIf}
    DetailPrint "Using $Python"

    ClearErrors             ; looking for Python sets the error flag when a key is missing
    SetOutPath "$INSTDIR"
    File /r /x __pycache__ "${DIST}/*"
    File "hamclock.ico"
    FileOpen $0 "$INSTDIR\VERSION" w        ; shown in the launcher's About box
    FileWrite $0 "${VERSION}"
    FileClose $0
    ${If} ${Errors}
        MessageBox MB_ICONSTOP|MB_OK "Could not write to $INSTDIR." /SD IDOK
        Abort "Could not write to $INSTDIR."
    ${EndIf}

    CreateShortcut "$DESKTOP\${APP}.lnk" "$PythonW" '"$INSTDIR\launcher.py"' "$INSTDIR\hamclock.ico"

    WriteUninstaller "$INSTDIR\uninstall.exe"
    WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "${APP}"
    WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\hamclock.ico"
    WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1
SectionEnd

; Python stays, as other programs may use it. Only our own files go: the folder is the user's choice
; and could hold other things.
Section "Uninstall"
    Delete "$DESKTOP\${APP}.lnk"
    RMDir /r "$INSTDIR\800x480"
    RMDir /r "$INSTDIR\1600x960"
    RMDir /r "$INSTDIR\2400x1440"
    RMDir /r "$INSTDIR\3200x1920"
    Delete "$INSTDIR\launcher.py"
    Delete "$INSTDIR\hamclock.ico"
    Delete "$INSTDIR\VERSION"
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"
    DeleteRegKey HKCU "${UNINST_KEY}"
SectionEnd
