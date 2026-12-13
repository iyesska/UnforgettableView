; UnforgettableView installer.
;
; Build the portable stage first:
;   powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
; Then compile this script with Inno Setup 6:
;   ISCC.exe /DAppVersion=0.1.14 /DStageDir=..\dist\UnforgettableView-0.1.14-portable-x64 ^
;            /DOutputDir=..\dist installer\UnforgettableView.iss

#define AppName "UnforgettableView"
#define AppPublisher "iyesska"
#define AppURL "https://github.com/iyesska/UnforgettableView"
#define AppExeName "UnforgettableView.exe"
#define AppId "{{7B1F0E2C-4A9D-4C3B-9F8E-2D5A6C1B7E40}"

#ifndef AppVersion
  #define AppVersion "0.1.14"
#endif
#ifndef StageDir
  #define StageDir "..\dist\UnforgettableView-" + AppVersion + "-portable-x64"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

[Setup]
AppId={#AppId}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}
AppUpdatesURL={#AppURL}/releases
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#OutputDir}
OutputBaseFilename={#AppName}-{#AppVersion}-setup-x64
SetupIconFile=..\assets\icons\unforgettable.ico
UninstallDisplayIcon={app}\{#AppExeName}
UninstallDisplayName={#AppName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
ChangesAssociations=yes
AllowNoIcons=yes
LicenseFile=..\LICENSE
VersionInfoCompany={#AppPublisher}
VersionInfoDescription={#AppName} installer
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVersion}
VersionInfoVersion={#AppVersion}
ShowLanguageDialog=auto

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[CustomMessages]
english.AssocTask=File associations
english.AssocTaskDesc=Add {#AppName} to Open with and the Explorer context menu, and offer it as the default viewer. Windows still asks before changing defaults.
english.DesktopIcon=Create a desktop shortcut
english.LaunchProgram=Launch {#AppName}
english.RunRegister=Register {#AppName} for supported files
spanish.AssocTask=Asociaciones de archivos
spanish.AssocTaskDesc=Añade {#AppName} a Abrir con y al menú contextual del Explorador, y lo ofrece como visor predeterminado. Windows seguirá preguntando antes de cambiar los valores predeterminados.
spanish.DesktopIcon=Crear un acceso directo en el escritorio
spanish.LaunchProgram=Iniciar {#AppName}
spanish.RunRegister=Registrar {#AppName} para los archivos compatibles

[Tasks]
Name: "fileassoc"; Description: "{cm:AssocTask}"; GroupDescription: "{cm:AssocTaskDesc}"; Flags: checkedonce
Name: "desktopicon"; Description: "{cm:DesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExeName}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExeName}"; Parameters: "--register --silent"; Tasks: fileassoc; Flags: runhidden; StatusMsg: "{cm:RunRegister}"
Filename: "{app}\{#AppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(AppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[UninstallRun]
Filename: "{app}\{#AppExeName}"; Parameters: "--unregister --silent"; Flags: runhidden; RunOnceId: "UnregisterHandler"
