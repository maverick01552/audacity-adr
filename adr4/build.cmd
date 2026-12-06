@echo off
rem Builds ADR Video for Audacity 4.
rem Output: D:\Audacity_ADR\build-adr4\ADR-Video-<version>.mext
rem         (drag it onto the Audacity 4 window to install)
rem Pass "dev" to also copy it into your Audacity 4 extensions folder.
setlocal
set HERE=%~dp0
set OUT=%HERE%..\build-adr4
set PATH=%LOCALAPPDATA%\Programs\Python\Python311\Scripts;%PATH%

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

if not exist "%OUT%\build.ninja" (
   cmake -G Ninja -S "%HERE%." -B "%OUT%" -DCMAKE_BUILD_TYPE=Release || exit /b 1
)
cmake --build "%OUT%" || exit /b 1

if /i "%1"=="dev" (
   tasklist /fi "imagename eq Audacity4.exe" | find /i "Audacity4.exe" >nul && (
      echo Close Audacity 4 first to update the dev install.
      exit /b 1
   )
   set DEST=%LOCALAPPDATA%\audacity\Audacity4\extensions\adr-video
   if exist "%DEST%" rmdir /s /q "%DEST%"
   xcopy /e /i /q /y "%OUT%\adr-video" "%DEST%\" >nul || exit /b 1
   echo Installed to %DEST%
)
echo Done.
