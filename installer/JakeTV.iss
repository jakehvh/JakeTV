#ifndef MyAppVersion
  #define MyAppVersion "1.1.0"
#endif
#ifndef MyAppSourceDir
  #define MyAppSourceDir "staging"
#endif
#ifndef MyAppOutputDir
  #define MyAppOutputDir "Output"
#endif

[Setup]
AppId={{B7E6F2D4-7A3F-4C5E-9F1D-2B6A8C0D3E4F}
AppName=JakeTV
AppVersion={#MyAppVersion}
AppVerName=JakeTV {#MyAppVersion}
AppPublisher=JakeTV
AppPublisherURL=https://github.com/jakehvh/JakeTV
AppSupportURL=https://github.com/jakehvh/JakeTV/issues
AppUpdatesURL=https://github.com/jakehvh/JakeTV/releases
DefaultDirName={commonpf}\JakeTV
DefaultGroupName=JakeTV
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#MyAppOutputDir}
OutputBaseFilename=JakeTV-Setup-{#MyAppVersion}
SetupIconFile=..\jaketv\resources\app.ico
UninstallDisplayIcon={app}\jaketv.exe
Compression=lzma2
SolidCompression=yes
MinVersion=10.0
CloseApplications=yes
RestartApplications=no
VersionInfoVersion={#MyAppVersion}.0
VersionInfoTextVersion={#MyAppVersion}
VersionInfoProductVersion={#MyAppVersion}.0
VersionInfoProductName=JakeTV
VersionInfoCompany=JakeTV
VersionInfoDescription=JakeTV Setup
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#MyAppSourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\JakeTV\JakeTV"; Filename: "{app}\jaketv.exe"
Name: "{autoprograms}\JakeTV\Uninstall JakeTV"; Filename: "{uninstallexe}"
Name: "{autodesktop}\JakeTV"; Filename: "{app}\jaketv.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\jaketv.exe"; Description: "{cm:LaunchProgram,JakeTV}"; Flags: nowait postinstall skipifsilent
