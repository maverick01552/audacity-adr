@echo off
rem Downloads what ADR Video builds against (not stored in the repository):
rem   qt\6.10.1\msvc2022_64   Qt 6.10.1 headers and import libraries (the Qt
rem                           version Audacity 4.0.x ships; no Qt DLLs are shipped)
rem   ffmpeg\ffmpeg-n8.1-...  FFmpeg 8.1 LGPL shared build (DLLs ship with the plugin)
rem Needs Python 3 (for aqtinstall) and Windows 10+ (curl and tar).
setlocal
cd /d "%~dp0"

if not exist "qt\6.10.1\msvc2022_64\include\QtQml" (
   echo Downloading Qt 6.10.1 headers and libraries...
   python -m pip install --quiet --upgrade aqtinstall || exit /b 1
   python -m aqt install-qt windows desktop 6.10.1 win64_msvc2022_64 -O qt --archives qtbase qtdeclarative || exit /b 1
)

set FFNAME=ffmpeg-n8.1-latest-win64-lgpl-shared-8.1
if not exist "ffmpeg\%FFNAME%\include" (
   echo Downloading FFmpeg 8.1 LGPL shared build...
   if not exist ffmpeg mkdir ffmpeg
   curl -L --fail -o "ffmpeg\%FFNAME%.zip" "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/%FFNAME%.zip" || exit /b 1
   tar -xf "ffmpeg\%FFNAME%.zip" -C ffmpeg || exit /b 1
   del "ffmpeg\%FFNAME%.zip"
)
echo Dependencies ready.
