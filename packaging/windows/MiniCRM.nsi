Unicode True
!include "MUI2.nsh"
!include "x64.nsh"
Name "MiniCRM"
OutFile "MiniCRM-Setup-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\MiniCRM"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "MiniCRM.ico"
!define MUI_UNICON "MiniCRM.ico"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Russian"
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "Нужна 64-разрядная Windows."
    Abort
  ${EndIf}
FunctionEnd
Section "MiniCRM"
  SetShellVarContext current
  SetOverwrite on
  !include "payload-install.nsh"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  !ifndef SMOKE
  CreateDirectory "$SMPROGRAMS\MiniCRM"
  CreateShortcut "$SMPROGRAMS\MiniCRM\MiniCRM.lnk" "$INSTDIR\MiniCRM.exe"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniCRM" "DisplayName" "MiniCRM"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniCRM" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniCRM" "DisplayIcon" "$INSTDIR\MiniCRM.exe"
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniCRM" "NoModify" 1
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniCRM" "NoRepair" 1
  !endif
SectionEnd
Section "Uninstall"
  SetShellVarContext current
  !include "payload-uninstall.nsh"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  !ifndef SMOKE
  Delete "$SMPROGRAMS\MiniCRM\MiniCRM.lnk"
  RMDir "$SMPROGRAMS\MiniCRM"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniCRM"
  !endif
SectionEnd