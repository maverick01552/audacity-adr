@echo off
rem Builds and runs the timecode unit test (drop-frame and round trips).
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set OUT=%~dp0..\build-tests\timecode
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /EHsc /std:c++17 /O2 /I"%~dp0..\common" "%~dp0TimecodeTest.cpp" "%~dp0..\common\Timecode.cpp" /Fe:"%OUT%\TimecodeTest.exe" /Fo:"%OUT%\\" >nul || exit /b 1
"%OUT%\TimecodeTest.exe"
