; The installer for one of the two apps: ISCC /DApp=Cove /DVersion=0.1.0 setup.iss
; It installs for the current user only, so Windows does not ask for an administrator.
#if App == "Cove"
  #define Title "Cove"
  #define Guid "{{7C0B3F0E-6B0A-4C0E-9C52-2D5B0E7A41C1}"
  #define Model "Cove.Home"
#else
  #define Title "Cove Player"
  #define Guid "{{A2F4D5B6-1E7C-4E57-8B4F-91C3A6D07E52}"
  #define Model "Cove.Player"
#endif
[Setup]
AppId={#Guid}
AppName={#Title}
AppVersion={#Version}
AppVerName={#Title} {#Version}
AppPublisher=Cove
AppPublisherURL=https://github.com/mimmick/Cove
VersionInfoVersion={#Version}
DefaultDirName={localappdata}\Programs\{#App}
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
CloseApplications=force
RestartApplications=no
SetupIconFile=..\icons\{#App}.ico
UninstallDisplayIcon={app}\{#App}.exe
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
OutputDir=..\target\release\packages
OutputBaseFilename={#App}-Windows-{#Version}-x64-setup
[Files]
Source: "..\target\release\{#App}.exe"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{userprograms}\{#Title}"; Filename: "{app}\{#App}.exe"; AppUserModelID: "{#Model}"
Name: "{userdesktop}\{#Title}"; Filename: "{app}\{#App}.exe"; AppUserModelID: "{#Model}"; Tasks: desktop
[Tasks]
Name: desktop; Description: "Add a desktop shortcut"; Flags: unchecked
[Registry]
Root: HKCU; Subkey: "Software\Cove"; Flags: uninsdeletekeyifempty
Root: HKCU; Subkey: "Software\Cove\{#App}"; ValueType: string; ValueName: "Path"; ValueData: "{app}\{#App}.exe"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Cove\{#App}"; ValueType: string; ValueName: "Version"; ValueData: "{#Version}"
[Run]
Filename: "{app}\{#App}.exe"; Description: "Open {#Title}"; Flags: nowait postinstall skipifsilent
Filename: "{app}\{#App}.exe"; Flags: nowait; Check: Relaunch
[Code]
function Relaunch: Boolean;
begin
  Result := WizardSilent and (Pos('/RELAUNCH', Uppercase(GetCmdTail)) > 0);
end;
procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Data: String;
begin
  if Step <> usPostUninstall then exit;
#if App == "Cove"
  RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'Cove');
  Data := ExpandConstant('{localappdata}\Cove\Home');
#else
  Data := ExpandConstant('{localappdata}\Cove\Player');
#endif
  if DirExists(Data) and not UninstallSilent then
    if MsgBox('Also remove your {#Title} settings and saved data from this PC?', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
      DelTree(Data, True, True, True);
end;
