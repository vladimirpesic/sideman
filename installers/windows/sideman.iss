; Sideman's Windows installer (plan §9.3, §11; task P9.1), built by release.yml with Inno Setup 6:
;   iscc /DVersion=<version> /DPlugins=<folder with VST3\Sideman.vst3 and CLAP\Sideman> /DOutput=<folder> sideman.iss
; Installs for every user: the VST3 in %CommonProgramFiles%\VST3 and the CLAP in %CommonProgramFiles%\CLAP\Sideman,
; each with the sound engine inside it. The uninstaller asks before removing the sound engine's files and kept takes.

#ifndef Version
  #error Version is required (/DVersion=1.0.0)
#endif
#ifndef Plugins
  #error Plugins is required (/DPlugins=<folder>)
#endif
#ifndef Output
  #define Output "."
#endif

[Setup]
AppId={{A3FE7A35-9E77-59E4-BE03-489D0F5E259A}
AppName=Sideman
AppVersion={#Version}
AppVerName=Sideman {#Version}
AppPublisher=bass1st
AppCopyright=Copyright (c) 2026 bass1st
DefaultDirName={commonpf64}\Sideman
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
LicenseFile=..\..\LICENSE
OutputDir={#Output}
OutputBaseFilename=Sideman-{#Version}-windows-x64-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Sideman
CloseApplications=yes

[Files]
Source: "{#Plugins}\VST3\Sideman.vst3\*"; DestDir: "{commoncf64}\VST3\Sideman.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "{#Plugins}\CLAP\Sideman\*"; DestDir: "{commoncf64}\CLAP\Sideman"; Flags: recursesubdirs createallsubdirs ignoreversion
Source: "..\..\docs\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Sideman.vst3"
Type: filesandordirs; Name: "{commoncf64}\CLAP\Sideman"

[Messages]
FinishedLabel=Sideman is installed. Rescan plugins in your DAW and add Sideman to a track. The first time, Sideman downloads its sound engine; you can keep working while it downloads.

[Code]
// The sound engine's files and kept takes are the user's: removed only when the user says so (plan §9.3).
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  if CurUninstallStep <> usPostUninstall then
    exit;
  Data := ExpandConstant('{localappdata}\Sideman');
  if not DirExists(Data) then
    exit;
  if UninstallSilent then
    exit;
  if MsgBox('Also remove the sound engine''s files and your kept takes in ' + Data + '?' + #13#10#13#10 +
            'Projects that use Sideman''s takes then miss them, unless the takes are embedded in the project.',
            mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
    DelTree(Data, True, True, True);
end;
