; ZEYQEN per-user installer (Inno Setup 6).
;
; Build (after a Release build):
;   iscc installer\inno\zeyqen.iss
;
; No administrator rights: everything is written under HKCU and
; %LOCALAPPDATA%. The browser extension is loaded by the browser from
; browser/chromium (store packaging is a separate release task).

#define AppName "ZEYQEN"
#define AppVersion "0.1.0"
#define AppPublisher "KAXOKAZE"
#define AppExe "zeyqen.exe"
#define HostExe "zeyqen-host.exe"
#define BuildDir "..\..\build\release"

; Set to the real extension IDs before a public build.
#define ChromeExtensionId "abcdefghijklmnopabcdefghijklmnop"
#define FirefoxExtensionId "zeyqen@zeyqen.org"

[Setup]
AppId={{7E4B2C0A-9D3F-4A61-B7E8-2C5D9F1A3B40}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={localappdata}\ZEYQEN
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=zeyqen-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\{#AppExe}
LicenseFile=..\..\LICENSE

[Files]
Source: "{#BuildDir}\app\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BuildDir}\host\{#HostExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\manifests\*.json.in"; DestDir: "{app}\manifests"; Flags: ignoreversion

[Dirs]
Name: "{app}\manifests"

[Tasks]
Name: "autostart"; Description: "Start ZEYQEN with Windows (core must support --core)"; GroupDescription: "Startup:"; Flags: unchecked

[Registry]
; Native Messaging host registration (per user).
Root: HKCU; Subkey: "Software\Google\Chrome\NativeMessagingHosts\com.zeyqen.host"; ValueType: string; ValueName: ""; ValueData: "{app}\manifests\com.zeyqen.host.chrome.json"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Microsoft\Edge\NativeMessagingHosts\com.zeyqen.host"; ValueType: string; ValueName: ""; ValueData: "{app}\manifests\com.zeyqen.host.chrome.json"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Mozilla\NativeMessagingHosts\com.zeyqen.host"; ValueType: string; ValueName: ""; ValueData: "{app}\manifests\com.zeyqen.host.firefox.json"; Flags: uninsdeletekey
; Optional autostart: opt-in only.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "ZEYQEN"; ValueData: """{app}\{#AppExe}"" --core"; Tasks: autostart; Flags: uninsdeletevalue

[UninstallDelete]
Type: files; Name: "{app}\allowed_origins.txt"
Type: files; Name: "{app}\manifests\com.zeyqen.host.chrome.json"
Type: files; Name: "{app}\manifests\com.zeyqen.host.firefox.json"
Type: dirifempty; Name: "{app}\manifests"
Type: dirifempty; Name: "{app}"

[Run]
Filename: "{app}\{#AppExe}"; Parameters: "--version"; Description: "Show installed version"; Flags: nowait postinstall skipifsilent

[Code]
procedure WriteManifest(const TemplateName, TargetName, ExtraKey, ExtraValue: string);
var
  Template, Content, HostPath: string;
  Raw: AnsiString;
begin
  Template := ExpandConstant('{app}\manifests\') + TemplateName;
  if not LoadStringFromFile(Template, Raw) then
  begin
    MsgBox('Missing manifest template: ' + Template, mbError, MB_OK);
    exit;
  end;
  Content := Raw;
  HostPath := ExpandConstant('{app}\{#HostExe}');
  StringChangeEx(HostPath, '\', '\\', True);  // JSON-escape the Windows path
  StringChangeEx(Content, '@HOST_PATH@', HostPath, True);
  StringChangeEx(Content, '@EXTRA_KEY@', ExtraKey, True);
  StringChangeEx(Content, '@EXTRA_VALUE@', ExtraValue, True);
  Raw := Content;
  SaveStringToFile(ExpandConstant('{app}\manifests\') + TargetName, Raw, False);
end;

procedure WriteAllowedOrigins();
var
  Raw: AnsiString;
begin
  // The host validates the browser-provided origin against this file.
  Raw := '{#ChromeExtensionId}' + #13#10;
  SaveStringToFile(ExpandConstant('{app}\allowed_origins.txt'), Raw, False);
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    WriteAllowedOrigins();
    WriteManifest('com.zeyqen.host.chrome.json.in', 'com.zeyqen.host.chrome.json',
      'allowed_origins', 'chrome-extension://{#ChromeExtensionId}/');
    WriteManifest('com.zeyqen.host.firefox.json.in', 'com.zeyqen.host.firefox.json',
      'allowed_extensions', '{#FirefoxExtensionId}');
    DeleteFile(ExpandConstant('{app}\manifests\com.zeyqen.host.chrome.json.in'));
    DeleteFile(ExpandConstant('{app}\manifests\com.zeyqen.host.firefox.json.in'));
  end;
end;
