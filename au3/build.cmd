@echo off
rem Builds ADR Video for Audacity 3 (mod-adr.dll, an Audacity module).
rem Audacity 3 modules must be built inside an Audacity source tree of the
rem exact version they run in, so this fetches Audacity 3.7.9 into ..\audacity
rem and builds there (the first build takes a long time).
rem Output: D:\Audacity_ADR\build\ADR-Video-<version>-Audacity3.zip
rem Requires: Visual Studio 2022/2026 with C++, Python 3 with conan 2 (pip install conan),
rem           git, and fetch-deps.cmd run once for FFmpeg.

setlocal
set ROOT=%~dp0..\
set SRC=%ROOT%audacity
set OUT=%ROOT%build
set PATH=%LOCALAPPDATA%\Programs\Python\Python311\Scripts;%PATH%

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

if not exist "%SRC%\CMakeLists.txt" (
   git clone --depth 1 --branch Audacity-3.7.9 https://github.com/audacity/audacity.git "%SRC%" || exit /b 1
)
findstr /c:"../au3" "%SRC%\modules\CMakeLists.txt" >nul || (
   >>"%SRC%\modules\CMakeLists.txt" echo add_subdirectory^( "${CMAKE_SOURCE_DIR}/../au3" "${CMAKE_CURRENT_BINARY_DIR}/mod-adr" ^)
)

rem CMake 3.31 can't find VS 2026's C++ runtime DLLs on its own; Audacity
rem copies them next to Audacity.exe, so name them explicitly.
for /d %%d in ("%VS%\VC\Redist\MSVC\*") do if exist "%%d\x64\Microsoft.VC145.CRT" set "CRT=%%d\x64\Microsoft.VC145.CRT"
set "CRTARG="
if defined CRT (
   set "CRT=%CRT:\=/%"
)
if defined CRT set "CRTARG=-DCMAKE_INSTALL_SYSTEM_RUNTIME_LIBS=%CRT%/msvcp140.dll;%CRT%/msvcp140_1.dll;%CRT%/msvcp140_2.dll;%CRT%/vcruntime140.dll;%CRT%/vcruntime140_1.dll"

if not exist "%OUT%\build.ninja" (
   cmake -G Ninja -S "%SRC%" -B "%OUT%" -DCMAKE_BUILD_TYPE=Release -DAUDACITY_BUILD_LEVEL=2 "%CRTARG%" || exit /b 1
)
rem With Ninja, Conan copies dependency DLLs (wxWidgets etc.) one folder too
rem deep. Put them next to the executables.
if exist "%OUT%\Release\Release\*.dll" xcopy /d /y /q "%OUT%\Release\Release\*.dll" "%OUT%\Release\" >nul

cmake --build "%OUT%" --target adr-package || exit /b 1
echo Done.
