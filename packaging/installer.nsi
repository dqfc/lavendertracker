; The installer for Windows. installer.cmake runs this and passes in:
;   VERSION, ICON, PICTURE, OUTPUT   as they say
;   FILES                   a pattern for all files of the program
;   REMOVE_LIST             a script that deletes exactly those files again
;
; It installs for the current user, so it does not need an administrator.
; For silent use: setup.exe /S [/D=C:\Folder], and uninstall.exe /S.

Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel user
ManifestDPIAware true

!include MUI2.nsh
!include WinVer.nsh
!include x64.nsh
!include LogicLib.nsh
!include FileFunc.nsh
!include "${REMOVE_LIST}"

!define NAME "Lavender Tracker"
!define EXE "lavendertracker.exe"
!define SONG "LavenderTracker.Song"
!define UNINSTALL "Software\Microsoft\Windows\CurrentVersion\Uninstall\LavenderTracker"

Name "${NAME}"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\Lavender Tracker"
InstallDirRegKey HKCU "${UNINSTALL}" "InstallLocation"
BrandingText "${NAME} ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey ProductName "${NAME}"
VIAddVersionKey ProductVersion "${VERSION}"
VIAddVersionKey FileVersion "${VERSION}"
VIAddVersionKey FileDescription "${NAME} Setup"
VIAddVersionKey LegalCopyright "MIT licence"

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${PICTURE}"
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_SMALLDESC
!define MUI_FINISHPAGE_TITLE "${NAME} is ready"
!define MUI_FINISHPAGE_TEXT "You will find it in the Start menu.$\r$\n$\r$\nIf you have never used a tracker, choose $\"Take the guided tour$\" when it starts. It builds a first beat with you in about five minutes."
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_TEXT "Start ${NAME} now"
!define MUI_UNCONFIRMPAGE_TEXT_TOP "This removes ${NAME} from your computer. Your songs and settings stay."

!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; Windows does not let go of the files of a program that is running.
!macro WAIT_UNTIL_CLOSED FOLDER
  ${Do}
    ${IfNot} ${FileExists} "${FOLDER}\${EXE}"
      ${Break}
    ${EndIf}
    ClearErrors
    FileOpen $R9 "${FOLDER}\${EXE}" a
    ${IfNot} ${Errors}
      FileClose $R9
      ${Break}
    ${EndIf}
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "${NAME} is still open. Save your song and close it, then choose Retry." /SD IDCANCEL IDRETRY +3
    SetErrorLevel 3
    Abort "${NAME} is still open."
  ${Loop}
!macroend

!macro TELL_WINDOWS_ABOUT_FILE_TYPES
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
!macroend

Section "${NAME}" SEC_PROGRAM
  SectionIn RO

  ; Take out the version that is there, wherever it is, so that no old files stay.
  ReadRegStr $0 HKCU "${UNINSTALL}" "InstallLocation"
  ${If} $0 != ""
  ${AndIf} ${FileExists} "$0\uninstall.exe"
    !insertmacro WAIT_UNTIL_CLOSED "$0"
    InitPluginsDir
    CopyFiles /SILENT "$0\uninstall.exe" "$PLUGINSDIR\old.exe"
    ExecWait '"$PLUGINSDIR\old.exe" /S _?=$0'
  ${EndIf}
  !insertmacro WAIT_UNTIL_CLOSED "$INSTDIR"

  SetOutPath "$INSTDIR"
  File /r "${FILES}"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\${NAME}.lnk" "$INSTDIR\${EXE}" "" "" "" "" "" "Make music by filling in a grid"

  ; The entry under Settings, Apps
  WriteRegStr HKCU "${UNINSTALL}" "DisplayName" "${NAME}"
  WriteRegStr HKCU "${UNINSTALL}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINSTALL}" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr HKCU "${UNINSTALL}" "Publisher" "dqfc"
  WriteRegStr HKCU "${UNINSTALL}" "URLInfoAbout" "https://dqfc.github.io/lavendertracker/"
  WriteRegStr HKCU "${UNINSTALL}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINSTALL}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINSTALL}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINSTALL}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINSTALL}" "NoRepair" 1
  SectionGetSize ${SEC_PROGRAM} $0
  WriteRegDWORD HKCU "${UNINSTALL}" "EstimatedSize" $0

  ; Its own songs open with a double-click. The songs of other trackers keep the
  ; program they have, and offer this one under "Open with".
  WriteRegStr HKCU "Software\Classes\${SONG}" "" "Lavender Tracker song"
  WriteRegStr HKCU "Software\Classes\${SONG}\DefaultIcon" "" "$INSTDIR\${EXE},0"
  WriteRegStr HKCU "Software\Classes\${SONG}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'
  WriteRegStr HKCU "Software\Classes\.lavender" "" "${SONG}"
  WriteRegStr HKCU "Software\Classes\Applications\${EXE}" "FriendlyAppName" "${NAME}"
  WriteRegStr HKCU "Software\Classes\Applications\${EXE}\shell\open\command" "" '"$INSTDIR\${EXE}" "%1"'
  !macro CAN_OPEN TYPE
    WriteRegStr HKCU "Software\Classes\Applications\${EXE}\SupportedTypes" "${TYPE}" ""
  !macroend
  !insertmacro CAN_OPEN ".lavender"
  !insertmacro CAN_OPEN ".it"
  !insertmacro CAN_OPEN ".xm"
  !insertmacro CAN_OPEN ".s3m"
  !insertmacro CAN_OPEN ".mod"
  !insertmacro TELL_WINDOWS_ABOUT_FILE_TYPES
SectionEnd

Section "Icon on the desktop" SEC_DESKTOP
  CreateShortcut "$DESKTOP\${NAME}.lnk" "$INSTDIR\${EXE}"
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SEC_PROGRAM} "The program with its manual and all sounds. Files ending in .lavender will open with it."
  !insertmacro MUI_DESCRIPTION_TEXT ${SEC_DESKTOP} "Puts an icon on your desktop. The program is in the Start menu either way."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Function .onInit
  ${IfNot} ${RunningX64}
  ${OrIfNot} ${AtLeastWin10}
    MessageBox MB_OK|MB_ICONSTOP "${NAME} needs a 64-bit version of Windows 10 or 11." /SD IDOK
    SetErrorLevel 2
    Quit
  ${EndIf}
  ; When it is an update, someone who deleted the desktop icon does not want it back.
  ReadRegStr $0 HKCU "${UNINSTALL}" "InstallLocation"
  ${If} $0 != ""
  ${AndIfNot} ${FileExists} "$DESKTOP\${NAME}.lnk"
    !insertmacro UnselectSection ${SEC_DESKTOP}
  ${EndIf}
FunctionEnd

Section "Uninstall"
  !insertmacro WAIT_UNTIL_CLOSED "$INSTDIR"
  !insertmacro REMOVE_FILES
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"                         ; only if nothing else is in it
  Delete "$SMPROGRAMS\${NAME}.lnk"
  Delete "$DESKTOP\${NAME}.lnk"
  DeleteRegKey HKCU "${UNINSTALL}"
  DeleteRegKey HKCU "Software\Classes\${SONG}"
  DeleteRegKey HKCU "Software\Classes\Applications\${EXE}"
  ReadRegStr $0 HKCU "Software\Classes\.lavender" ""
  ${If} $0 == "${SONG}"
    DeleteRegValue HKCU "Software\Classes\.lavender" ""
    DeleteRegKey /ifempty HKCU "Software\Classes\.lavender"
  ${EndIf}
  !insertmacro TELL_WINDOWS_ABOUT_FILE_TYPES
SectionEnd
