; Instalador de Windows de VOX-SYTH (Inno Setup 6): VST3 en un solo .exe.
; Lo compila GitHub Actions:  ISCC /DAppVersion=1.0.0 /DBuildDir=<carpeta de artefactos> installer\VoxSyth.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build\VST3\Release"
#endif

[Setup]
; No cambies AppId: es lo que permite actualizar encima y desinstalar.
AppId={{B5D90E37-61FA-4C8E-A2D4-93B7F1E60C28}
AppName=VOX-SYTH
AppVersion={#AppVersion}
AppVerName=VOX-SYTH {#AppVersion}
AppPublisher=THE HEADQUARTERS
VersionInfoVersion={#AppVersion}
VersionInfoDescription=Instalador de VOX-SYTH (VST3)
DefaultDirName={commonpf64}\VOX-SYTH
; La carpeta de VST3 es fija: todos los DAW revisan la misma, así que no se pregunta.
DisableWelcomePage=no
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
DirExistsWarning=no
UsePreviousAppDir=no
UninstallDisplayName=VOX-SYTH
UninstallDisplayIcon={app}\vox-syth.ico
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; Si un DAW tiene el plugin abierto, ofrece cerrarlo antes de copiar.
CloseApplications=yes
CloseApplicationsFilter=*.vst3,*.dll,*.exe
RestartApplications=no
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile=vox-syth.ico
WizardImageFile=wizard-side.bmp
WizardSmallImageFile=wizard-small.bmp
OutputDir=..\dist-installer
OutputBaseFilename=VOX-SYTH-Instalador-Windows

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
es.FinishedLabelNoIcons=VOX-SYTH ya está instalado.%n%nAbre tu DAW y vuelve a escanear los plugins. En FL Studio: Options > Manage plugins > Find installed plugins.
en.FinishedLabelNoIcons=VOX-SYTH is installed.%n%nOpen your DAW and rescan plugins. In FL Studio: Options > Manage plugins > Find installed plugins.

[InstallDelete]
; Limpia una versión anterior para no mezclar archivos.
Type: filesandordirs; Name: "{commoncf64}\VST3\VOX-SYTH.vst3"

[Files]
Source: "{#BuildDir}\VOX-SYTH.vst3\*"; DestDir: "{commoncf64}\VST3\VOX-SYTH.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "vox-syth.ico"; DestDir: "{app}"; Flags: ignoreversion

[UninstallDelete]
Type: dirifempty; Name: "{commoncf64}\VST3\VOX-SYTH.vst3"
Type: dirifempty; Name: "{app}"
