#define Launcher "retroZ Launcher.exe"
#define ProgId "retroZ.ROM"
#define Classes "Software\Classes"
#dim CartridgeExtensions[15] {"nes", "fds", "sfc", "smc", "gb", "gbc", "gba", "nds", "z64", "n64", "v64", "smd", "sms", "gg", "32x"}
#define Index 0

[Setup]
AppId={{C7604D91-FA87-4A61-B02E-28DCC0B0428E}
AppName=retroZ
AppVersion={#DisplayVersion}
AppPublisher=retroZ
AppPublisherURL=https://github.com/s4njee/retroZ
DefaultDirName={localappdata}\Programs\retroZ
PrivilegesRequired=lowest
ArchitecturesAllowed=x64os
ArchitecturesInstallIn64BitMode=x64os
MinVersion=10.0
DisableProgramGroupPage=yes
DisableDirPage=auto
ChangesAssociations=yes
RestartApplications=no
UninstallDisplayIcon={app}\{#Launcher}
VersionInfoVersion={#ResourceVersion}
VersionInfoProductTextVersion={#DisplayVersion}
SetupIconFile=..\..\assets\retroz.ico

[Tasks]
Name: "openwith"; Description: "Show retroZ in Open with for cartridge files"; Flags: unchecked

[Files]
Source: "{#Payload}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{userprograms}\retroZ"; Filename: "{app}\{#Launcher}"; WorkingDir: "{app}"

[Registry]
Root: HKCU; Subkey: "{#Classes}\{#ProgId}"; ValueType: string; ValueData: "retroZ"; Tasks: openwith; Flags: uninsdeletekey
Root: HKCU; Subkey: "{#Classes}\{#ProgId}\DefaultIcon"; ValueType: string; ValueData: """{app}\{#Launcher}"",0"; Tasks: openwith
Root: HKCU; Subkey: "{#Classes}\{#ProgId}\shell\open\command"; ValueType: string; ValueData: """{app}\{#Launcher}"" ""%1"""; Tasks: openwith
Root: HKCU; Subkey: "{#Classes}\{#ProgId}"; Tasks: not openwith; Flags: deletekey

#sub RegisterCartridge
#define Key Classes + "\." + CartridgeExtensions[Index] + "\OpenWithProgids"
Root: HKCU; Subkey: "{#Key}"; ValueType: string; ValueName: "{#ProgId}"; Tasks: openwith; Flags: uninsdeletevalue
Root: HKCU; Subkey: "{#Key}"; ValueName: "{#ProgId}"; Tasks: not openwith; Flags: deletevalue
#endsub

#for {Index = 0; Index < DimOf(CartridgeExtensions); Index++} RegisterCartridge

[Code]
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if FileExists(ExpandConstant('{app}\portable.txt')) then
    Result := 'Choose a different folder. This folder contains a portable retroZ installation.';
end;
