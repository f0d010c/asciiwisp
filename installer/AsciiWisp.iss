#define AppVersion "1.0.4"

[Setup]
AppId={{B6074F9B-9B5E-444B-849E-170DA6014A45}
AppName=AsciiWisp
AppVersion={#AppVersion}
AppPublisher=f0d010c
AppPublisherURL=https://github.com/f0d010c/asciiwisp
DefaultDirName={localappdata}\Programs\AsciiWisp
DefaultGroupName=AsciiWisp
AllowNoIcons=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
SetupIconFile=..\assets\ascii-tree.ico
UninstallDisplayIcon={app}\AsciiWisp.exe
LicenseFile=..\LICENSE
OutputDir=..\build\dist
OutputBaseFilename=AsciiWisp-{#AppVersion}-Windows-x64-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Files]
Source: "..\build\Release\AsciiWisp.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\Release\AsciiWispD3D11.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "..\presets\*.ini"; DestDir: "{app}\presets"; Flags: onlyifdoesntexist uninsneveruninstall

[Icons]
Name: "{group}\AsciiWisp"; Filename: "{app}\AsciiWisp.exe"; Parameters: "--wallpaper --settings"
Name: "{userdesktop}\AsciiWisp"; Filename: "{app}\AsciiWisp.exe"; Parameters: "--wallpaper --settings"; Tasks: desktopicon

[Run]
Filename: "{app}\AsciiWisp.exe"; Parameters: "--wallpaper --settings"; Description: "Launch AsciiWisp"; Flags: nowait postinstall skipifsilent

[Code]
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command: String;
  RunKey: String;
begin
  if CurUninstallStep <> usUninstall then
    exit;
  RunKey := 'Software\Microsoft\Windows\CurrentVersion\Run';
  if RegQueryStringValue(HKCU, RunKey, 'AsciiWallpaperEngine', Command) then
    if (CompareText(Command, '"' + ExpandConstant('{app}\AsciiWisp.exe') + '" --wallpaper') = 0) or
       (CompareText(Command, '"' + ExpandConstant('{app}\AsciiWispD3D11.exe') + '" --wallpaper') = 0) then
      RegDeleteValue(HKCU, RunKey, 'AsciiWallpaperEngine');
end;
