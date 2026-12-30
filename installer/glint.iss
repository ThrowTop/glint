; Glint's installer (Inno Setup 7, 64-bit). dev.ps1 package compiles it with /DAppVersion=x.y.z /DSourceDir=<staged> /DOutputDir=<dist>.
; For this user only, without an administrator: %LOCALAPPDATA%\Programs\Glint. Run again, it updates.

#ifndef AppVersion
  #error AppVersion is required (dev.ps1 passes it).
#endif

[Setup]
; Never change AppId: it is how an installed copy is recognised, updated and uninstalled.
AppId={{9F406F8B-FD86-421B-A269-38AE5B8B2904}
AppName=Glint
AppVersion={#AppVersion}
AppPublisher=ThrowTop
AppPublisherURL=https://github.com/ThrowTop/glint
VersionInfoVersion={#AppVersion}
SetupArchitecture=x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
PrivilegesRequired=lowest
DefaultDirName={autopf}\Glint
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=yes
WizardStyle=modern dynamic
SetupIconFile=..\src\app\glint.ico
UninstallDisplayIcon={app}\glint.exe
; It has no window to close politely while it waits for its shortcut.
CloseApplications=force
RestartApplications=no
OutputDir={#OutputDir}
OutputBaseFilename=Glint-{#AppVersion}-Setup
Compression=lzma2/max
SolidCompression=yes

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion

[Tasks]
Name: "startup"; Description: "Open Glint at login"; Check: IsFirstInstall

[Icons]
Name: "{autoprograms}\Glint"; Filename: "{app}\glint.exe"

[Registry]
; As "Open at login" in the settings writes it (src/platform/windows_startup.cpp). An update leaves it as it was set there.
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "Glint"; ValueData: """{app}\glint.exe"""; Tasks: startup

[Run]
; Silent: at once.
Filename: "{app}\glint.exe"; Description: "Open Glint"; Flags: nowait postinstall

[Code]
const
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';

var
  FirstInstall, Updates, MovedAside, Installed: Boolean;

function InitializeSetup: Boolean;
begin
  FirstInstall := not FileExists(ExpandConstant('{localappdata}\Programs\Glint\unins000.exe'))
    and not DirExists(ExpandConstant('{localappdata}\Programs\Glint.previous'));
  Result := True;
end;

function IsFirstInstall: Boolean;
begin
  Result := FirstInstall;
end;

// Only the one of this folder: a build that runs from elsewhere goes on.
procedure StopInstalled;
var
  Locator, Service, Processes, Process: Variant;
  I: Integer;
  Stopped: Boolean;
begin
  Stopped := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\CIMV2');
    Processes := Service.ExecQuery('SELECT ProcessId, ExecutablePath FROM Win32_Process WHERE Name = ''glint.exe''');
    for I := 0 to Processes.Count - 1 do
    begin
      Process := Processes.ItemIndex(I);
      if not VarIsNull(Process.ExecutablePath) then
        if CompareText(Process.ExecutablePath, ExpandConstant('{app}\glint.exe')) = 0 then
        begin
          Process.Terminate();
          Stopped := True;
        end;
    end;
  except
    Log('Stopping Glint failed: ' + GetExceptionMessage);
  end;
  // Windows releases a program's files a moment after it ends.
  if Stopped then
    Sleep(1000);
end;

// The old one is moved aside whole, so what a version no longer has goes, and an update that fails leaves all of it as it was.
// The user's own extensions are in the data folder.
function Previous: String;
begin
  Result := RemoveBackslash(ExpandConstant('{app}')) + '.previous';
end;

procedure RestorePrevious;
begin
  DelTree(ExpandConstant('{app}'), True, True, True);
  if RenameFile(Previous, ExpandConstant('{app}')) then
    Log('The one before is back')
  else
    Log('The one before could not be put back from ' + Previous);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Attempt: Integer;
begin
  Result := '';
  // As Glint itself starts it (src/app/update.cpp).
  Updates := WizardSilent and not FirstInstall;
  if DirExists(Previous) then
  begin
    // A setup before this one died in between.
    if FileExists(ExpandConstant('{app}\glint.exe')) then
      DelTree(Previous, True, True, True)
    else
      RestorePrevious;
  end;
  if not FileExists(ExpandConstant('{app}\glint.exe')) then
    Exit;
  StopInstalled;
  for Attempt := 1 to 10 do
  begin
    MovedAside := RenameFile(ExpandConstant('{app}'), Previous);
    if MovedAside then
      Exit;
    Sleep(500);
  end;
  Result := 'A file of Glint is in use, so nothing was changed. Close the program that uses it and run this again.';
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    Installed := True;
    if DirExists(Previous) and not DelTree(Previous, True, True, True) then
      Log('The one before could not be deleted; the next setup does it');
  end;
end;

procedure DeinitializeSetup;
var
  Code: Integer;
begin
  if Installed then
    Exit;
  if MovedAside then
    RestorePrevious;
  // An update that failed has ended Glint, and nobody sees why: the one that is there goes on.
  if Updates and FileExists(ExpandConstant('{app}\glint.exe')) then
    Exec(ExpandConstant('{app}\glint.exe'), '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Value, Data: String;
begin
  if CurUninstallStep = usUninstall then
  begin
    StopInstalled;
    if RegQueryStringValue(HKCU, RunKey, 'Glint', Value) then
      if CompareText(RemoveQuotes(Value), ExpandConstant('{app}\glint.exe')) = 0 then
        RegDeleteValue(HKCU, RunKey, 'Glint');
  end
  else if CurUninstallStep = usPostUninstall then
  begin
    // A data folder that the user has chosen elsewhere always stays.
    Data := ExpandConstant('{userappdata}\glint');
    if UninstallSilent then
      Exit;
    if MsgBox('Also delete your Glint settings, extensions and history from this PC?' + #13#10#13#10 +
        'Choose No to keep them for a later install.', mbConfirmation, MB_YESNO or MB_DEFBUTTON2) <> IDYES then
      Exit;
    DelTree(Data, True, True, True);
    DelTree(ExpandConstant('{localappdata}\glint'), True, True, True);
  end;
end;
