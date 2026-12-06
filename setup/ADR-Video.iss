; One installer for ADR Video in Audacity 4 and Audacity 3.7.9.
; Build with setup\build.cmd (it builds both plugins first).

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#define Root ".."
#define FFmpegDir Root + "\ffmpeg\ffmpeg-n8.1-latest-win64-lgpl-shared-8.1"

[Setup]
AppId={{6B1E2C7A-3F0D-4B8E-9C5A-ADB0D1E0F2A3}
AppName=ADR Video
AppVersion={#AppVersion}
AppVerName=ADR Video {#AppVersion}
AppPublisher=maverick01552
AppPublisherURL=https://github.com/maverick01552/audacity-adr
AppSupportURL=https://github.com/maverick01552/audacity-adr/issues
AppUpdatesURL=https://github.com/maverick01552/audacity-adr/releases
VersionInfoVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\ADR Video
DisableDirPage=yes
DisableProgramGroupPage=yes
; Everything goes in the user's own folders: no admin prompt.
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
CloseApplications=no
; Audacity 3 finds the module through AUDACITY_MODULES_PATH (see [Code]).
ChangesEnvironment=yes
OutputDir={#Root}\build-setup
OutputBaseFilename=ADR-Video-Setup-{#AppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=ADR Video {#AppVersion} (Audacity plugin)

[Messages]
SelectComponentsDesc=Which Audacity should ADR Video be added to?
SelectComponentsLabel2=Setup has ticked each Audacity it found on this computer. Any earlier ADR Video in the Audacity versions you choose is removed first.
FinishedLabelNoIcons=ADR Video is installed.%n%nStart Audacity and choose Tools > ADR Video. Click Guide in the ADR Video window for help.

[Components]
Name: "au4"; Description: "Audacity 4"
Name: "au3"; Description: "Audacity 3.7.9"

[Files]
; Audacity 4: an extension folder (what dragging the .mext onto Audacity makes).
; Both versions take FFmpeg from the same files, so the installer stores it once.
#define Au4Native "{localappdata}\audacity\Audacity4\extensions\adr-video\platform\windows\x86_64"
#define Au3FFmpeg "{userappdata}\audacity\modules\mod-adr-ffmpeg"
Source: "{#Root}\build-au4\adr-video\*"; Excludes: "av*.dll,sw*.dll"; DestDir: "{localappdata}\audacity\Audacity4\extensions\adr-video"; Components: au4; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#FFmpegDir}\bin\avformat-*.dll"; DestDir: "{#Au4Native}"; Components: au4; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\avcodec-*.dll"; DestDir: "{#Au4Native}"; Components: au4; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\avutil-*.dll"; DestDir: "{#Au4Native}"; Components: au4; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\swscale-*.dll"; DestDir: "{#Au4Native}"; Components: au4; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\swresample-*.dll"; DestDir: "{#Au4Native}"; Components: au4; Flags: ignoreversion
; Audacity 3: a module in the user's modules folder.
Source: "{#Root}\build\Release\modules\mod-adr.dll"; DestDir: "{userappdata}\audacity\modules"; Components: au3; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\avformat-*.dll"; DestDir: "{#Au3FFmpeg}"; Components: au3; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\avcodec-*.dll"; DestDir: "{#Au3FFmpeg}"; Components: au3; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\avutil-*.dll"; DestDir: "{#Au3FFmpeg}"; Components: au3; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\swscale-*.dll"; DestDir: "{#Au3FFmpeg}"; Components: au3; Flags: ignoreversion
Source: "{#FFmpegDir}\bin\swresample-*.dll"; DestDir: "{#Au3FFmpeg}"; Components: au3; Flags: ignoreversion
Source: "{#FFmpegDir}\LICENSE.txt"; DestDir: "{userappdata}\audacity\modules\mod-adr-ffmpeg"; DestName: "FFMPEG-LICENSE.txt"; Components: au3; Flags: ignoreversion
Source: "{#Root}\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
; Used during setup only.
Source: "{#Root}\build-setup\SetupHelper.dll"; Flags: dontcopy

[UninstallDelete]
Type: dirifempty; Name: "{localappdata}\audacity\Audacity4\extensions\adr-video"
Type: dirifempty; Name: "{userappdata}\audacity\modules\mod-adr-ffmpeg"

[Registry]
; ADR Video's own settings (window layout, options).
Root: HKCU; Subkey: "Software\Audacity ADR"; Flags: uninsdeletekey dontcreatekey

[Code]
function EnableAu3Module(CfgPath, DllPath: String): Integer;
  external 'EnableAu3Module@files:SetupHelper.dll stdcall setuponly delayload';
function EnableAu4Extension(ConfigPath: String): Integer;
  external 'EnableAu4Extension@files:SetupHelper.dll stdcall setuponly delayload';

var
  Au4Version, Au3Version: String;

function ShortVersion(V: String): String;
var
  I, Dots: Integer;
begin
  Result := '';
  Dots := 0;
  for I := 1 to Length(V) do begin
    if V[I] = '.' then begin
      Dots := Dots + 1;
      if Dots = 3 then Exit;
    end;
    Result := Result + V[I];
  end;
end;

{ Looks through the installed-programs list for Audacity. }
procedure FindAudacityIn(Root: Integer; const Key: String);
var
  Names: TArrayOfString;
  I: Integer;
  Name, Version: String;
begin
  if not RegGetSubkeyNames(Root, Key, Names) then Exit;
  for I := 0 to GetArrayLength(Names) - 1 do
    if RegQueryStringValue(Root, Key + '\' + Names[I], 'DisplayName', Name) then begin
      Version := '';
      RegQueryStringValue(Root, Key + '\' + Names[I], 'DisplayVersion', Version);
      if (Copy(Name, 1, 10) = 'Audacity 4') and (Au4Version = '') then
        Au4Version := ShortVersion(Version)
      else if (Copy(Name, 1, 10) = 'Audacity 3') and (Au3Version = '') then
        Au3Version := ShortVersion(Version);
    end;
end;

procedure FindAudacity;
var
  Key: String;
begin
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall';
  FindAudacityIn(HKEY_LOCAL_MACHINE_64, Key);
  FindAudacityIn(HKEY_LOCAL_MACHINE_32, Key);
  FindAudacityIn(HKEY_CURRENT_USER, Key);
end;

function Au4ExtensionsDir: String;
begin
  Result := ExpandConstant('{localappdata}\audacity\Audacity4\extensions');
end;

function Au3ModulesDir: String;
begin
  Result := ExpandConstant('{userappdata}\audacity\modules');
end;

{ Earlier copies of ADR Video in Audacity 4: any extension folder whose
  manifest is ADR Video's (dragging a .mext in makes "ADR-Video-x_<id>"). }
function FindOldAu4: TArrayOfString;
var
  Rec: TFindRec;
  Manifest: AnsiString;
  Dir: String;
  N: Integer;
begin
  N := 0;
  SetArrayLength(Result, 0);
  if FindFirst(Au4ExtensionsDir + '\*', Rec) then
  try
    repeat
      if ((Rec.Attributes and FILE_ATTRIBUTE_DIRECTORY) <> 0) and
         (Rec.Name <> '.') and (Rec.Name <> '..') then begin
        Dir := Au4ExtensionsDir + '\' + Rec.Name;
        if LoadStringFromFile(Dir + '\manifest.json', Manifest) and
           ((Pos('extensions/adr-video', String(Manifest)) > 0) or
            (Pos('extensions\/adr-video', String(Manifest)) > 0)) then begin
          SetArrayLength(Result, N + 1);
          Result[N] := Dir;
          N := N + 1;
        end;
      end;
    until not FindNext(Rec);
  finally
    FindClose(Rec);
  end;
end;

function FindOldAu3: TArrayOfString;
var
  N: Integer;
begin
  N := 0;
  SetArrayLength(Result, 0);
  if FileExists(Au3ModulesDir + '\mod-adr.dll') then begin
    SetArrayLength(Result, N + 1);
    Result[N] := Au3ModulesDir + '\mod-adr.dll';
    N := N + 1;
  end;
  if DirExists(Au3ModulesDir + '\mod-adr-ffmpeg') then begin
    SetArrayLength(Result, N + 1);
    Result[N] := Au3ModulesDir + '\mod-adr-ffmpeg';
  end;
end;

function IsRunning(const ExeName: String): Boolean;
var
  Locator, Service, Found: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Found := Service.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name = ''' + ExeName + '''');
    Result := Found.Count > 0;
  except
    Result := False;
  end;
end;

{ Asks the user to close Audacity until they have, or cancel. }
function AudacityClosed(CheckAu4, CheckAu3: Boolean): Boolean;
var
  Names: String;
begin
  repeat
    Names := '';
    if CheckAu4 and IsRunning('Audacity4.exe') then Names := 'Audacity 4';
    if CheckAu3 and IsRunning('Audacity.exe') then begin
      if Names <> '' then Names := Names + ' and ';
      Names := Names + 'Audacity 3';
    end;
    Result := Names = '';
    if Result then Exit;
  until SuppressibleMsgBox('Please close ' + Names + ', then click Retry.',
                           mbError, MB_RETRYCANCEL, IDCANCEL) = IDCANCEL;
end;

procedure InitializeWizard;
var
  List: TNewCheckListBox;
begin
  FindAudacity;
  List := WizardForm.ComponentsList;

  if Au4Version <> '' then
    List.ItemSubItem[0] := 'Found ' + Au4Version
  else
    List.ItemSubItem[0] := 'Not found';

  if Au3Version = '' then
    List.ItemSubItem[1] := 'Not found'
  else if Au3Version = '3.7.9' then
    List.ItemSubItem[1] := 'Found 3.7.9'
  else begin
    { Audacity 3 only loads modules built for its exact version. }
    List.ItemSubItem[1] := 'Found ' + Au3Version + ', needs 3.7.9';
    List.ItemEnabled[1] := False;
  end;

  List.Checked[0] := Au4Version <> '';
  List.Checked[1] := Au3Version = '3.7.9';
  { Nothing found: offer Audacity 4, the current version. }
  if not List.Checked[0] and not List.Checked[1] then
    List.Checked[0] := True;
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = wpSelectComponents then begin
    if not WizardIsComponentSelected('au4') and not WizardIsComponentSelected('au3') then begin
      SuppressibleMsgBox('Choose at least one Audacity version.', mbError, MB_OK, IDOK);
      Result := False;
    end;
  end
  else if CurPageID = wpReady then
    Result := AudacityClosed(WizardIsComponentSelected('au4'), WizardIsComponentSelected('au3'));
end;

function ListPaths(const Paths: TArrayOfString; const Space, NewLine: String): String;
var
  I: Integer;
begin
  Result := '';
  for I := 0 to GetArrayLength(Paths) - 1 do
    Result := Result + Space + Paths[I] + NewLine;
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
var
  Old: String;
begin
  Result := MemoComponentsInfo;
  Old := '';
  if WizardIsComponentSelected('au4') then
    Old := Old + ListPaths(FindOldAu4, Space, NewLine);
  if WizardIsComponentSelected('au3') then
    Old := Old + ListPaths(FindOldAu3, Space, NewLine);
  if Old <> '' then
    Result := Result + NewLine + NewLine + 'Earlier ADR Video to remove first:' + NewLine + Old;
end;

procedure RemoveOldVersions;
var
  Paths: TArrayOfString;
  I: Integer;
begin
  if WizardIsComponentSelected('au4') then begin
    Paths := FindOldAu4;
    for I := 0 to GetArrayLength(Paths) - 1 do
      DelTree(Paths[I], True, True, True);
  end;
  if WizardIsComponentSelected('au3') then begin
    DeleteFile(Au3ModulesDir + '\mod-adr.dll');
    DelTree(Au3ModulesDir + '\mod-adr-ffmpeg', True, True, True);
  end;
end;

{ On Windows, Audacity 3 looks for modules only next to Audacity.exe (Program
  Files, needs admin) and in the folders listed in AUDACITY_MODULES_PATH. So
  the module goes in the user's own folder, listed in that variable. }
const
  ModulesVar = 'AUDACITY_MODULES_PATH';

{ The variable's entries without ours (and without empty ones). }
function ModulesPathWithout(const Value, Dir: String): String;
var
  Rest, Item: String;
  P: Integer;
begin
  Result := '';
  Rest := Value + ';';
  repeat
    P := Pos(';', Rest);
    Item := Trim(Copy(Rest, 1, P - 1));
    Rest := Copy(Rest, P + 1, Length(Rest));
    if (Item <> '') and (CompareText(RemoveBackslashUnlessRoot(Item), Dir) <> 0) then begin
      if Result <> '' then Result := Result + ';';
      Result := Result + Item;
    end;
  until Rest = '';
end;

procedure AddModulesPath;
var
  Value: String;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, 'Environment', ModulesVar, Value) then
    Value := '';
  Value := ModulesPathWithout(Value, Au3ModulesDir);
  if Value <> '' then Value := Value + ';';
  RegWriteExpandStringValue(HKEY_CURRENT_USER, 'Environment', ModulesVar, Value + Au3ModulesDir);
end;

procedure RemoveModulesPath;
var
  Value: String;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, 'Environment', ModulesVar, Value) then Exit;
  Value := ModulesPathWithout(Value, Au3ModulesDir);
  if Value = '' then
    RegDeleteValue(HKEY_CURRENT_USER, 'Environment', ModulesVar)
  else
    RegWriteExpandStringValue(HKEY_CURRENT_USER, 'Environment', ModulesVar, Value);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then
    RemoveModulesPath;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssInstall then
    RemoveOldVersions
  else if CurStep = ssPostInstall then begin
    { Switch ADR Video on, so there is nothing to enable in Audacity. }
    if WizardIsComponentSelected('au4') then
      if EnableAu4Extension(Au4ExtensionsDir + '\config.json') <> 0 then
        SuppressibleMsgBox('ADR Video is installed in Audacity 4. The first time you choose ' +
          'Tools > ADR Video, Audacity asks to enable it: click Yes.', mbInformation, MB_OK, IDOK);
    if WizardIsComponentSelected('au3') then
      AddModulesPath;
    if WizardIsComponentSelected('au3') then
      if EnableAu3Module(ExpandConstant('{userappdata}\audacity\audacity.cfg'),
                         Au3ModulesDir + '\mod-adr.dll') <> 0 then
        SuppressibleMsgBox('ADR Video is installed in Audacity 3, but Setup could not switch it on. ' +
          'In Audacity 3 go to Edit > Preferences > Modules, set mod-adr to Enabled, ' +
          'and restart Audacity.', mbInformation, MB_OK, IDOK);
  end;
end;

function InitializeUninstall: Boolean;
begin
  Result := AudacityClosed(True, True);
end;
