; UnforgettableView installer.
;
; Build the portable stage first:
;   powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
; Then compile this script with Inno Setup 6:
;   ISCC.exe /DAppVersion=0.1.21 /DStageDir=..\dist\UnforgettableView-0.1.21-portable-x64 ^
;            /DOutputDir=..\dist installer\UnforgettableView.iss

#define AppName "UnforgettableView"
#define AppPublisher "iyesska"
#define AppCopyright "Copyright (C) 2026 iyesska"
#define AppURL "https://github.com/iyesska/UnforgettableView"
#define AppExeName "UnforgettableView.exe"
#define AppId "{{7B1F0E2C-4A9D-4C3B-9F8E-2D5A6C1B7E40}"

#ifndef AppVersion
  #define AppVersion "0.1.21"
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
AppCopyright={#AppCopyright}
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
VersionInfoCopyright={#AppCopyright}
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
english.AssocTaskDesc=Add {#AppName} to Open with and the Explorer context menu, and register it so the viewer can offer itself as the default. You can change or undo defaults at any time.
english.DesktopIcon=Create a desktop shortcut
english.LaunchProgram=Launch {#AppName}
english.RunRegister=Register {#AppName} for supported files
spanish.AssocTask=Asociaciones de archivos
spanish.AssocTaskDesc=Añade {#AppName} a Abrir con y al menú contextual del Explorador, y lo registra para que el visor pueda ofrecerse como predeterminado. Puedes cambiar o deshacer los valores predeterminados cuando quieras.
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
