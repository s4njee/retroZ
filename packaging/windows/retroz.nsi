Unicode true
Name "retroZ"
OutFile "${OUTPUT_FILE}"
InstallDir "$LOCALAPPDATA\Programs\retroZ"
InstallDirRegKey HKCU "Software\retroZ" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "retroZ"
VIAddVersionKey "FileDescription" "retroZ setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "retroZ contributors"

!include "MUI2.nsh"
!include "x64.nsh"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

!ifdef SIGN_COMMAND
    !uninstfinalize '${SIGN_COMMAND} "%1"' = 0
!endif

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_OK|MB_ICONSTOP "This package requires 64-bit Windows."
        Abort
    ${EndIf}
    SetRegView 64
FunctionEnd

!macro AddFileType Extension
    WriteRegStr HKCU "Software\Classes\${Extension}\OpenWithProgids" "retroZ.Game" ""
!macroend

!macro RemoveFileType Extension
    DeleteRegValue HKCU "Software\Classes\${Extension}\OpenWithProgids" "retroZ.Game"
    DeleteRegKey /ifempty HKCU "Software\Classes\${Extension}\OpenWithProgids"
!macroend

!macro GameFileTypes Function
    !insertmacro ${Function} ".sfc"
    !insertmacro ${Function} ".smc"
    !insertmacro ${Function} ".nes"
    !insertmacro ${Function} ".gb"
    !insertmacro ${Function} ".gbc"
    !insertmacro ${Function} ".gba"
    !insertmacro ${Function} ".nds"
    !insertmacro ${Function} ".n64"
    !insertmacro ${Function} ".z64"
    !insertmacro ${Function} ".md"
    !insertmacro ${Function} ".sms"
    !insertmacro ${Function} ".gg"
    !insertmacro ${Function} ".pce"
    !insertmacro ${Function} ".chd"
!macroend

Section "retroZ"
    SetShellVarContext current
    SetOutPath "$INSTDIR"
    File /r /x "portable.txt" "${PAYLOAD_DIR}\*"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    CreateShortcut "$SMPROGRAMS\retroZ.lnk" "$INSTDIR\retroz.exe"

    WriteRegStr HKCU "Software\retroZ" "InstallDir" "$INSTDIR"
    WriteRegStr HKCU "Software\Classes\retroZ.Game" "" "retroZ game image"
    WriteRegStr HKCU "Software\Classes\retroZ.Game\DefaultIcon" "" '"$INSTDIR\retroz.exe",0'
    WriteRegStr HKCU "Software\Classes\retroZ.Game\shell\open\command" "" '"$INSTDIR\retroz.exe" "%1"'
    !insertmacro GameFileTypes AddFileType
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'

    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\retroZ" "DisplayName" "retroZ"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\retroZ" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\retroZ" "DisplayIcon" "$INSTDIR\retroz.exe"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\retroZ" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\retroZ" "NoModify" 1
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\retroZ" "NoRepair" 1
SectionEnd

Section "Uninstall"
    SetRegView 64
    SetShellVarContext current
    !insertmacro GameFileTypes RemoveFileType
    DeleteRegKey HKCU "Software\Classes\retroZ.Game"
    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\retroZ"
    DeleteRegValue HKCU "Software\retroZ" "InstallDir"
    DeleteRegKey /ifempty HKCU "Software\retroZ"
    System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
    Delete "$SMPROGRAMS\retroZ.lnk"
    !include "${UNINSTALL_FILES}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
