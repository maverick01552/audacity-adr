@echo off
rem Builds DecoderTest against the same FFmpeg as the plugin, makes 20 s test
rem videos (B-frames, keyframe every 2 s) and checks frame-accurate seeking.
rem Build the plugin first (adr4\build.cmd): this reuses its import libraries.
setlocal
set HERE=%~dp0
set FF=%HERE%..\..\ffmpeg\ffmpeg-n8.1-latest-win64-lgpl-shared-8.1
set OUT=%HERE%..\..\build-adr4\decoder-test
set IMPLIB=%HERE%..\..\build-adr4\ffmpeg-implib

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

if not exist "%IMPLIB%\avformat.lib" (
   echo Build the plugin first: adr4\build.cmd
   exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /EHsc /O2 /std:c++17 /I"%FF%\include" "%HERE%DecoderTest.cpp" "%HERE%..\VideoDecoder.cpp" ^
   /Fo"%OUT%\\" /Fe"%OUT%\DecoderTest.exe" /link "%IMPLIB%\avformat.lib" "%IMPLIB%\avcodec.lib" "%IMPLIB%\avutil.lib" || exit /b 1

set PATH=%FF%\bin;%PATH%
if not exist "%OUT%\test24.mp4" ffmpeg -v error -f lavfi -i testsrc=duration=20:size=640x360:rate=24 -c:v mpeg4 -q:v 4 -g 48 -bf 2 "%OUT%\test24.mp4" || exit /b 1
if not exist "%OUT%\test2997.mkv" ffmpeg -v error -f lavfi -i testsrc=duration=20:size=640x360:rate=30000/1001 -c:v mpeg4 -q:v 4 -g 60 -bf 2 "%OUT%\test2997.mkv" || exit /b 1

"%OUT%\DecoderTest.exe" "%OUT%\test24.mp4" || exit /b 1
"%OUT%\DecoderTest.exe" "%OUT%\test2997.mkv" || exit /b 1
