@echo off
rem Builds both plugins and the Windows installer:
rem   build-setup\ADR-Video-Setup-<version>.exe
rem Requires Inno Setup 6 (winget install JRSoftware.InnoSetup) plus what
rem au4\build.cmd and au3\build.cmd need.
setlocal
set ROOT=%~dp0..\
set /p VERSION=<"%ROOT%VERSION"

call "%ROOT%au4\build.cmd" || exit /b 1
call "%ROOT%au3\build.cmd" || exit /b 1

set "ISCC=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" set "ISCC=%ProgramFiles%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (
   echo Inno Setup 6 not found: winget install JRSoftware.InnoSetup
   exit /b 1
)

rem The installer runs as a 32-bit process, so its helper DLL is 32-bit.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
if not exist "%ROOT%build-setup\obj" mkdir "%ROOT%build-setup\obj"
cl /nologo /std:c++17 /O2 /MT /EHsc /LD /DUNICODE /D_UNICODE "%~dp0SetupHelper.cpp" /Fo"%ROOT%build-setup\obj\\" /Fe"%ROOT%build-setup\SetupHelper.dll" /link /NOIMPLIB >nul || exit /b 1

"%ISCC%" /Q /DAppVersion=%VERSION% "%~dp0ADR-Video.iss" || exit /b 1
echo Built %ROOT%build-setup\ADR-Video-Setup-%VERSION%.exe
