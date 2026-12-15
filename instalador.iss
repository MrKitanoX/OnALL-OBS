; Uso: ISCC instalador.iss   (teste sem administrador: ISCC /DTESTE instalador.iss)
#define Versao "0.3.1"
[Setup]
#ifdef TESTE
AppId=OnALLOBSTeste
PrivilegesRequired=lowest
OutputBaseFilename=teste-instalador
OutputDir=build
CreateUninstallRegKey=no
Uninstallable=no
#else
AppId={{62CC10F2-F973-456B-9EE6-6842D4A365A0}
PrivilegesRequired=admin
OutputBaseFilename=OnALL-OBS-{#Versao}-instalador
OutputDir=dist
#endif
AppName=OnALL OBS
AppVersion={#Versao}
AppPublisher=OnALL OBS
AppPublisherURL=https://github.com/MrKitanoX/OnALL-OBS
DefaultDirName={commonappdata}\obs-studio\plugins\onall-obs
UsePreviousAppDir=no
DisableDirPage=yes
DisableProgramGroupPage=yes
LicenseFile=LICENSE
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\onall-obs.dll

[Languages]
Name: "pt"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"

[Files]
Source: "build\Release\onall-obs.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENSE"; DestDir: "{app}\data"; Flags: ignoreversion
Source: "README.md"; DestDir: "{app}\data"; DestName: "LEIA-ME.md"; Flags: ignoreversion

; Client ID do OnALL OBS, para entrar com um clique. Sem ele, o plugin pede o cadastro na primeira vez.
Source: "apps.json"; DestDir: "{app}\data"; Flags: ignoreversion skipifsourcedoesntexist

[Messages]
pt.FinishedLabel=O OnALL OBS foi instalado. Se o OBS estiver aberto, feche e abra de novo.%n%nO painel aparece à direita na primeira vez. Depois, ele fica no menu Painéis do OBS.

; O plugin se chamava MultiLive. Os dois juntos no OBS brigariam pelas mesmas portas e lives:
; o instalador remove o antigo (as contas e ajustes ficam e o OnALL OBS traz sozinho).
[InstallDelete]
Type: filesandordirs; Name: "{commonappdata}\obs-studio\plugins\multilive"

[Code]
const
  ANTIGO = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{B0F2B5C7-5C5B-4C0E-9D55-6B1B0C7E4A11}_is1';

procedure CurStepChanged(Etapa: TSetupStep);
var
  Desinstalar: String;
  Codigo: Integer;
begin
  if Etapa <> ssInstall then
    exit;
  if RegQueryStringValue(HKLM64, ANTIGO, 'UninstallString', Desinstalar) or
     RegQueryStringValue(HKLM32, ANTIGO, 'UninstallString', Desinstalar) then
  begin
    Desinstalar := RemoveQuotes(Desinstalar);
    if FileExists(Desinstalar) then
      Exec(Desinstalar, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, Codigo);
  end;
end;
