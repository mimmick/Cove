; The installer of one app, for the current user only, so Windows does not ask for an administrator.
; build.sh gives it APP, TITLE, VERSION, EXE, LOADER and OUT.
; /S installs without questions, and /RELAUNCH opens the app afterwards. Updates use both.
Unicode true
!include MUI2.nsh
!include FileFunc.nsh
Name "${TITLE}"
OutFile "${OUT}"
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\${APP}"
SetCompressor /SOLID lzma
ManifestSupportedOS Win10
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${TITLE}"
VIAddVersionKey "FileDescription" "${TITLE} installer"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" ""
!define MUI_ICON "../icons/${APP}.ico"
!define MUI_UNICON "../icons/${APP}.ico"
!define MUI_WELCOMEPAGE_TITLE "Install ${TITLE} ${VERSION}"
!define MUI_WELCOMEPAGE_TEXT "This is an experimental version of ${TITLE} for Windows.$\r$\n$\r$\nIt is installed for you only. If ${TITLE} is open, it closes first."
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP}.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open ${TITLE}"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!define GONE "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP}"
!if ${APP} == "Cove"
  !define WINDOW "CoveHome"
  !define DATA "Home"
!else
  !define WINDOW "CovePlayer"
  !define DATA "Player"
!endif

; Asks the running app to close, and waits until its file can be replaced.
!macro CLOSE
  StrCpy $1 0
  FindWindow $0 "${WINDOW}"
  StrCmp $0 0 +2
    SendMessage $0 16 0 0 /TIMEOUT=5000
  again:
    ClearErrors
    IfFileExists "$INSTDIR\${APP}.exe" 0 free
    FileOpen $2 "$INSTDIR\${APP}.exe" a
    IfErrors busy
    FileClose $2
    Goto free
  busy:
    Sleep 250
    IntOp $1 $1 + 1
    IntCmp $1 60 0 again 0
    MessageBox MB_OK|MB_ICONEXCLAMATION "${TITLE} is still open. Close it, then try again." /SD IDOK
    IfSilent 0 noRestart
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/RELAUNCH" $1
    IfErrors noRestart
    FindWindow $0 "${WINDOW}"
    StrCmp $0 0 0 noRestart
    Exec '"$INSTDIR\${APP}.exe"'
  noRestart:
    SetErrorLevel 2
    Quit
  free:
!macroend

Section
  !insertmacro CLOSE
  SetOutPath "$INSTDIR"
  File "/oname=${APP}.exe" "${EXE}"
  File "/oname=WebView2Loader.dll" "${LOADER}"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\${TITLE}.lnk" "$INSTDIR\${APP}.exe"
  ; Cove and Cove Player find each other here.
  WriteRegStr HKCU "Software\Cove\${APP}" "Path" "$INSTDIR\${APP}.exe"
  WriteRegStr HKCU "Software\Cove\${APP}" "Version" "${VERSION}"
  WriteRegStr HKCU "${GONE}" "DisplayName" "${TITLE}"
  WriteRegStr HKCU "${GONE}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${GONE}" "DisplayIcon" "$INSTDIR\${APP}.exe"
  WriteRegStr HKCU "${GONE}" "Publisher" "Cove"
  WriteRegStr HKCU "${GONE}" "URLInfoAbout" "https://github.com/mimmick/Cove"
  WriteRegStr HKCU "${GONE}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${GONE}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${GONE}" "NoModify" 1
  WriteRegDWORD HKCU "${GONE}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKCU "${GONE}" "EstimatedSize" $0
SectionEnd
Function .onInstSuccess
  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/RELAUNCH" $1
  IfErrors done
    Exec '"$INSTDIR\${APP}.exe"'
  done:
FunctionEnd

Section Uninstall
  !insertmacro CLOSE
  Delete "$INSTDIR\${APP}.exe"
  Delete "$INSTDIR\WebView2Loader.dll"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${TITLE}.lnk"
  DeleteRegKey HKCU "${GONE}"
  DeleteRegKey HKCU "Software\Cove\${APP}"
  DeleteRegKey /ifempty HKCU "Software\Cove"
!if ${APP} == "Cove"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "Cove"
!endif
  MessageBox MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2 "Also remove your ${TITLE} settings and saved data from this PC?" /SD IDNO IDNO keep
    RMDir /r "$LOCALAPPDATA\Cove\${DATA}"
    RMDir "$LOCALAPPDATA\Cove"
  keep:
SectionEnd
