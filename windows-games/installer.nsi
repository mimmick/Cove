; A normal installer, for one user, without asking for an administrator. build.sh gives it NAME, VERSION, DIR, ICON and OUT.
Unicode true
!include MUI2.nsh
!include FileFunc.nsh
Name "${NAME}"
OutFile "${OUT}"
Icon "${ICON}"
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\${NAME}"
InstallDirRegKey HKCU "Software\${NAME}" "Folder"
SetCompressor /SOLID lzma
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${NAME}"
VIAddVersionKey "FileDescription" "${NAME} installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" ""
!define MUI_ICON "${ICON}"
!define MUI_FINISHPAGE_RUN "$INSTDIR\${NAME}.exe"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!define GONE "Software\Microsoft\Windows\CurrentVersion\Uninstall\${NAME}"

Section
    SetOutPath "$INSTDIR"
    ClearErrors
    File "${DIR}\${NAME}.exe"
    IfErrors 0 +3
        MessageBox MB_OK|MB_ICONEXCLAMATION "${NAME} is still running. Close it, then install again." /SD IDOK
        Abort
    File "${DIR}\SDL3.dll"
    File "${DIR}\av_libglesv2.dll"
    File "${DIR}\NOTICES.txt"
    WriteUninstaller "$INSTDIR\uninstall.exe"
    CreateShortcut "$SMPROGRAMS\${NAME}.lnk" "$INSTDIR\${NAME}.exe"
    WriteRegStr HKCU "Software\${NAME}" "Folder" "$INSTDIR"
    WriteRegStr HKCU "${GONE}" "DisplayName" "${NAME}"
    WriteRegStr HKCU "${GONE}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${GONE}" "DisplayIcon" "$INSTDIR\${NAME}.exe"
    WriteRegStr HKCU "${GONE}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKCU "${GONE}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
    WriteRegDWORD HKCU "${GONE}" "NoModify" 1
    WriteRegDWORD HKCU "${GONE}" "NoRepair" 1
    ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
    WriteRegDWORD HKCU "${GONE}" "EstimatedSize" $0
SectionEnd

; Settings and records stay, in %APPDATA%\NAME
Section Uninstall
    Delete "$INSTDIR\${NAME}.exe"
    Delete "$INSTDIR\SDL3.dll"
    Delete "$INSTDIR\av_libglesv2.dll"
    Delete "$INSTDIR\NOTICES.txt"
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"
    Delete "$SMPROGRAMS\${NAME}.lnk"
    DeleteRegKey HKCU "${GONE}"
    DeleteRegKey HKCU "Software\${NAME}"
SectionEnd
