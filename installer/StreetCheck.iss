; Instalador de Windows de STREET CHECK (Inno Setup 6): VST3 + AAX en un solo .exe.
; Lo compila GitHub Actions:  ISCC /DAppVersion=1.0.0 /DBuildDir=<carpeta de artefactos> installer\StreetCheck.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build\StreetCheck_artefacts\Release"
#endif

[Setup]
; No cambies AppId: es lo que permite actualizar encima y desinstalar.
AppId={{7C1E5A90-3D64-4F2B-9B17-5E08A2C4D613}
AppName=STREET CHECK
AppVersion={#AppVersion}
AppVerName=STREET CHECK {#AppVersion}
AppPublisher=The Headquarters
VersionInfoVersion={#AppVersion}
VersionInfoDescription=Instalador de STREET CHECK (VST3 y AAX)
DefaultDirName={commonpf64}\STREET CHECK
; Las carpetas de VST3 y AAX son fijas: todos los DAW revisan las mismas, así que no se pregunta.
DisableWelcomePage=no
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
DirExistsWarning=no
UsePreviousAppDir=no
UninstallDisplayName=STREET CHECK
UninstallDisplayIcon={app}\street-check.ico
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
; Si un DAW tiene el plugin abierto, ofrece cerrarlo antes de copiar.
CloseApplications=yes
CloseApplicationsFilter=*.vst3,*.aaxplugin,*.dll,*.exe
RestartApplications=no
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
SetupIconFile=street-check.ico
WizardImageFile=wizard-side.bmp
WizardSmallImageFile=wizard-small.bmp
OutputDir=..\dist-installer
OutputBaseFilename=STREET-CHECK-Instalador-Windows

[Languages]
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
es.TypeStd=Recomendada (VST3)
es.TypeFull=Completa (VST3 y AAX)
es.TypeCustom=Personalizada
es.CompVst3=VST3: FL Studio, Ableton Live, Cubase, Studio One, Reaper
es.CompAax=AAX sin firma PACE: solo abre en Pro Tools Developer
en.TypeStd=Recommended (VST3)
en.TypeFull=Full (VST3 and AAX)
en.TypeCustom=Custom
en.CompVst3=VST3: FL Studio, Ableton Live, Cubase, Studio One, Reaper
en.CompAax=AAX without PACE signature: opens in Pro Tools Developer only

[Types]
Name: "std"; Description: "{cm:TypeStd}"
Name: "full"; Description: "{cm:TypeFull}"
Name: "custom"; Description: "{cm:TypeCustom}"; Flags: iscustom

[Components]
Name: "vst3"; Description: "{cm:CompVst3}"; Types: std full custom
Name: "aax"; Description: "{cm:CompAax}"; Types: full

[Messages]
es.FinishedLabelNoIcons=STREET CHECK ya está instalado.%n%nAbre tu DAW y vuelve a escanear los plugins. En FL Studio: Options > Manage plugins > Find installed plugins.
en.FinishedLabelNoIcons=STREET CHECK is installed.%n%nOpen your DAW and rescan plugins. In FL Studio: Options > Manage plugins > Find installed plugins.

[InstallDelete]
; Limpia una versión anterior para no mezclar archivos.
Type: filesandordirs; Name: "{commoncf64}\VST3\STREET CHECK.vst3"
Type: filesandordirs; Name: "{commoncf64}\Avid\Audio\Plug-Ins\STREET CHECK.aaxplugin"

[Files]
Source: "{#BuildDir}\VST3\STREET CHECK.vst3\*"; DestDir: "{commoncf64}\VST3\STREET CHECK.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#BuildDir}\AAX\STREET CHECK.aaxplugin\*"; DestDir: "{commoncf64}\Avid\Audio\Plug-Ins\STREET CHECK.aaxplugin"; Components: aax; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "street-check.ico"; DestDir: "{app}"; Flags: ignoreversion

[UninstallDelete]
Type: dirifempty; Name: "{commoncf64}\VST3\STREET CHECK.vst3"
Type: dirifempty; Name: "{commoncf64}\Avid\Audio\Plug-Ins\STREET CHECK.aaxplugin"
Type: dirifempty; Name: "{app}"
