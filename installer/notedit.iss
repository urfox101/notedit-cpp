; ============================================================================
; NotEdit installer (Inno Setup 6)
;
; Compile from the repository root or from installer\ (paths are relative to
; this script's folder):
;   ISCC.exe /DAppVersion=0.9.1 /DSourceExe=..\build\notedit.exe /DOutputDir=..\dist installer\notedit.iss
;
; Every #define below can be overridden on the ISCC command line with /D.
; ============================================================================

#ifndef AppVersion
  #define AppVersion "0.9.1"
#endif
#ifndef SourceExe
  #define SourceExe "..\build\notedit.exe"
#endif
#ifndef OutputDir
  #define OutputDir "..\dist"
#endif

#define AppName "NotEdit"
#define AppPublisher "urfox101"
#define AppURL "https://github.com/urfox101/notedit-cpp"
#define AppExeName "notedit.exe"
; Shell verb key name used by the app itself (src/win32_shell.cpp). Keep in sync.
#define ShellKeyName "NotEdit"

[Setup]
; Fixed GUID identifying this application to Windows. Never change it between
; releases, or upgrades will install side by side instead of replacing the old version.
AppId={{981FB062-E929-4A9F-86C1-B2210A917815}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
AppPublisherURL={#AppURL}
AppSupportURL={#AppURL}/issues
AppUpdatesURL={#AppURL}/releases
AppCopyright=Copyright (c) {#AppPublisher}, MIT License

; Per-user install by default (no UAC prompt). The user may choose all-users on the dialog.
DefaultDirName={autopf}\NotEdit-Cpp
DefaultGroupName=NotEdit
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog

; 64-bit only. Files are installed into the native Program Files on x64.
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

SetupIconFile=..\assets\icon.ico
UninstallDisplayIcon={app}\{#AppExeName}
UninstallDisplayName={#AppName} {#AppVersion}
LicenseFile=..\LICENSE

Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern

OutputDir={#OutputDir}
OutputBaseFilename=notedit-cpp-v{#AppVersion}-windows-x86_64-setup

; Tells Explorer that file associations / environment may have changed.
ChangesAssociations=yes
ChangesEnvironment=yes
; Closes a running NotEdit during install or uninstall instead of failing on locked files.
CloseApplications=yes

VersionInfoVersion={#AppVersion}
VersionInfoCompany={#AppPublisher}
VersionInfoProductName={#AppName}
VersionInfoProductVersion={#AppVersion}
VersionInfoDescription={#AppName} text and hex editor setup

[Languages]
; English ships with Inno Setup. Traditional Chinese is the vendored translation in Languages\.
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "chinesetraditional"; MessagesFile: "Languages\ChineseTraditional.isl"

[CustomMessages]
; Every task description and menu label added by this script is defined in both languages.
english.TaskContextMenu=Add "Open with NotEdit" to the Explorer right-click menu (files, folders and folder background)
english.TaskOpenWith=Register NotEdit in the "Open with" list for common text and code files
english.TaskAssociate=Associate common text files with NotEdit (optional; does not change the default app)
english.TaskDesktopIcon=Create a desktop shortcut
english.TaskAddToPath=Add NotEdit to PATH so it can be started from a command prompt
english.MenuOpenWith=Open with NotEdit
english.LaunchApp=Launch NotEdit
english.DeleteSettings=Also delete NotEdit settings, session and recovery data in %APPDATA%\notedit? Choose No to keep them.
english.ProgIdName=NotEdit text file

chinesetraditional.TaskContextMenu=在檔案總管右鍵選單加入「使用 NotEdit 開啟」（檔案、資料夾與資料夾背景）
chinesetraditional.TaskOpenWith=將 NotEdit 登錄到「開啟檔案的應用程式」清單（常見文字與程式碼檔）
chinesetraditional.TaskAssociate=將常見文字檔關聯到 NotEdit（可選；不會變更預設應用程式）
chinesetraditional.TaskDesktopIcon=建立桌面捷徑
chinesetraditional.TaskAddToPath=將 NotEdit 加入 PATH，可從命令提示字元啟動
chinesetraditional.MenuOpenWith=使用 NotEdit 開啟
chinesetraditional.LaunchApp=啟動 NotEdit
chinesetraditional.DeleteSettings=是否同時刪除 NotEdit 的設定、工作階段與復原資料（%APPDATA%\notedit）？選「否」會保留這些資料。
chinesetraditional.ProgIdName=NotEdit 文字檔

[Tasks]
; checkedonce = checked by default on the first install only.
Name: "contextmenu"; Description: "{cm:TaskContextMenu}"; Flags: checkedonce
Name: "openwith"; Description: "{cm:TaskOpenWith}"; Flags: checkedonce
Name: "associate"; Description: "{cm:TaskAssociate}"; Flags: unchecked
Name: "desktopicon"; Description: "{cm:TaskDesktopIcon}"; Flags: unchecked
Name: "addtopath"; Description: "{cm:TaskAddToPath}"; Flags: unchecked

[Files]
Source: "{#SourceExe}"; DestDir: "{app}"; DestName: "{#AppExeName}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
; Icon pack used at runtime by the toolbar (SVG files plus their manifest).
Source: "..\assets\icons\*.svg"; DestDir: "{app}\assets\icons"; Flags: ignoreversion
Source: "..\assets\icons\manifest.json"; DestDir: "{app}\assets\icons"; Flags: ignoreversion

[Icons]
Name: "{group}\NotEdit"; Filename: "{app}\{#AppExeName}"
Name: "{group}\{cm:UninstallProgram,NotEdit}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\NotEdit"; Filename: "{app}\{#AppExeName}"; Tasks: desktopicon

[Registry]
; ---- contextmenu: Explorer right-click verbs --------------------------------
; HKA means HKCU for per-user installs and HKLM for all-users installs.
; uninsdeletekey removes the whole verb key on uninstall.
; The key names and command format match src/win32_shell.cpp so the app's own
; remove command and this uninstaller clean up the same keys.

; All files (*)
Root: HKA; Subkey: "Software\Classes\*\shell\{#ShellKeyName}"; ValueType: string; ValueName: ""; ValueData: "{cm:MenuOpenWith}"; Flags: uninsdeletekey; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\*\shell\{#ShellKeyName}"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\{#AppExeName}"; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\*\shell\{#ShellKeyName}\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExeName}"" ""%1"""; Tasks: contextmenu

; Folders
Root: HKA; Subkey: "Software\Classes\Directory\shell\{#ShellKeyName}"; ValueType: string; ValueName: ""; ValueData: "{cm:MenuOpenWith}"; Flags: uninsdeletekey; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\{#ShellKeyName}"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\{#AppExeName}"; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\shell\{#ShellKeyName}\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExeName}"" ""%V"""; Tasks: contextmenu

; Folder background (right-click on empty space inside a folder)
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\{#ShellKeyName}"; ValueType: string; ValueName: ""; ValueData: "{cm:MenuOpenWith}"; Flags: uninsdeletekey; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\{#ShellKeyName}"; ValueType: string; ValueName: "Icon"; ValueData: "{app}\{#AppExeName}"; Tasks: contextmenu
Root: HKA; Subkey: "Software\Classes\Directory\Background\shell\{#ShellKeyName}\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExeName}"" ""%V"""; Tasks: contextmenu

; ---- openwith: "Open with" list entry (Applications\notedit.exe) -------------
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "{#AppName}"; Flags: uninsdeletekey; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExeName}"" ""%1"""; Tasks: openwith
; Extensions NotEdit is offered for (SupportedTypes is read by "Open with").
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".txt"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".log"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".ini"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".md"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".json"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".xml"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".yaml"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".yml"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".toml"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".csv"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".cfg"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".conf"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".c"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".h"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".cpp"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".hpp"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".py"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".js"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".ts"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".html"; ValueData: ""; Tasks: openwith
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExeName}\SupportedTypes"; ValueType: string; ValueName: ".css"; ValueData: ""; Tasks: openwith

; ---- associate: ProgID plus OpenWithProgids (no default-handler takeover) -----
; The ProgID is only offered in "Open with"; the user's default app is untouched.
Root: HKA; Subkey: "Software\Classes\NotEdit.TextFile"; ValueType: string; ValueName: ""; ValueData: "{cm:ProgIdName}"; Flags: uninsdeletekey; Tasks: associate
Root: HKA; Subkey: "Software\Classes\NotEdit.TextFile\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\{#AppExeName},0"; Tasks: associate
Root: HKA; Subkey: "Software\Classes\NotEdit.TextFile\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\{#AppExeName}"" ""%1"""; Tasks: associate
; Each OpenWithProgids entry is a REG_NONE value named after the ProgID.
Root: HKA; Subkey: "Software\Classes\.txt\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.log\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.ini\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.md\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.json\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.xml\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.yaml\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.yml\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.toml\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.csv\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.cfg\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate
Root: HKA; Subkey: "Software\Classes\.conf\OpenWithProgids"; ValueType: none; ValueName: "NotEdit.TextFile"; Flags: uninsdeletevalue; Tasks: associate

[Run]
; Optional launch on the finish page. Not shown or run in silent installs.
Filename: "{app}\{#AppExeName}"; Description: "{cm:LaunchApp}"; Flags: nowait postinstall skipifsilent

[Code]
// ---------------------------------------------------------------------------
// PATH handling for the "addtopath" task.
//  * Per-user install  -> HKCU\Environment\Path
//  * All-users install -> HKLM\SYSTEM\...\Session Manager\Environment\Path
// Entries are compared case-insensitively and a trailing backslash is ignored,
// so the directory is never added twice. Only entries equal to {app} are removed
// on uninstall; other PATH entries are left untouched.
// ---------------------------------------------------------------------------

function PathRootKey(): Integer;
begin
  if IsAdminInstallMode then
    Result := HKEY_LOCAL_MACHINE
  else
    Result := HKEY_CURRENT_USER;
end;

function PathValueKey(): String;
begin
  if IsAdminInstallMode then
    Result := 'SYSTEM\CurrentControlSet\Control\Session Manager\Environment'
  else
    Result := 'Environment';
end;

// Normalises one PATH entry for comparison.
function NormalizePathEntry(const Entry: String): String;
begin
  Result := Lowercase(RemoveBackslashUnlessRoot(Trim(Entry)));
end;

procedure AddDirToPath(const Dir: String);
var
  Current, Updated: String;
  Pos_: Integer;
  Remaining, Item: String;
  Found: Boolean;
begin
  if not RegQueryStringValue(PathRootKey(), PathValueKey(), 'Path', Current) then
    Current := '';

  // Already present? Walk the ';'-separated list and compare each entry.
  Found := False;
  Remaining := Current;
  while (Remaining <> '') and (not Found) do
  begin
    Pos_ := Pos(';', Remaining);
    if Pos_ = 0 then
    begin
      Item := Remaining;
      Remaining := '';
    end
    else
    begin
      Item := Copy(Remaining, 1, Pos_ - 1);
      Delete(Remaining, 1, Pos_);
    end;
    if NormalizePathEntry(Item) = NormalizePathEntry(Dir) then
      Found := True;
  end;
  if Found then
    Exit;

  Updated := Current;
  if (Updated <> '') and (Copy(Updated, Length(Updated), 1) <> ';') then
    Updated := Updated + ';';
  Updated := Updated + Dir;

  // REG_EXPAND_SZ keeps any %VARIABLE% references already present in PATH.
  RegWriteExpandStringValue(PathRootKey(), PathValueKey(), 'Path', Updated);
end;

procedure RemoveDirFromPath(const Dir: String);
var
  Current, Rebuilt: String;
  Pos_: Integer;
  Remaining, Item: String;
  Changed: Boolean;
begin
  if not RegQueryStringValue(PathRootKey(), PathValueKey(), 'Path', Current) then
    Exit;

  Changed := False;
  Rebuilt := '';
  Remaining := Current;
  while Remaining <> '' do
  begin
    Pos_ := Pos(';', Remaining);
    if Pos_ = 0 then
    begin
      Item := Remaining;
      Remaining := '';
    end
    else
    begin
      Item := Copy(Remaining, 1, Pos_ - 1);
      Delete(Remaining, 1, Pos_);
    end;

    if (Item <> '') and (NormalizePathEntry(Item) = NormalizePathEntry(Dir)) then
      Changed := True
    else if Item <> '' then
    begin
      if Rebuilt <> '' then
        Rebuilt := Rebuilt + ';';
      Rebuilt := Rebuilt + Item;
    end;
  end;

  if Changed then
    RegWriteExpandStringValue(PathRootKey(), PathValueKey(), 'Path', Rebuilt);
end;

// Install: after files are copied, add {app} to PATH if the user picked the task.
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if (CurStep = ssPostInstall) and WizardIsTaskSelected('addtopath') then
    AddDirToPath(ExpandConstant('{app}'));
end;

// Uninstall: confirm the settings deletion, and clean up the HKCU keys the app
// itself may have written (its own "remove" command, or a per-user install from
// an older build), and remove our PATH entry.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  SettingsDir: String;
begin
  if CurUninstallStep = usUninstall then
  begin
    // Settings are only removed on explicit consent. Default is No, and the
    // question is never asked in silent uninstalls (they keep the data).
    SettingsDir := ExpandConstant('{userappdata}\notedit');
    if (not UninstallSilent()) and DirExists(SettingsDir) then
    begin
      if MsgBox(ExpandConstant('{cm:DeleteSettings}'), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then
        DelTree(SettingsDir, True, True, True);
    end;
  end;

  if CurUninstallStep = usPostUninstall then
  begin
    // Keys written by the app's own "use NotEdit" command (HKCU only).
    RegDeleteKeyIncludingSubkeys(HKEY_CURRENT_USER, 'Software\Classes\*\shell\{#ShellKeyName}');
    RegDeleteKeyIncludingSubkeys(HKEY_CURRENT_USER, 'Software\Classes\Directory\shell\{#ShellKeyName}');
    RegDeleteKeyIncludingSubkeys(HKEY_CURRENT_USER, 'Software\Classes\Directory\Background\shell\{#ShellKeyName}');
    RemoveDirFromPath(ExpandConstant('{app}'));
  end;
end;
