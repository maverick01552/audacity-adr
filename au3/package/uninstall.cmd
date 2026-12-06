@echo off
rem Removes ADR Video for Audacity 3 for the current user.
setlocal
set "DEST=%APPDATA%\audacity\modules"

tasklist /fi "imagename eq Audacity.exe" | find /i "Audacity.exe" >nul && (
   echo Please close Audacity first, then run this again.
   pause
   exit /b 1
)

del /q "%DEST%\mod-adr.dll" 2>nul
rmdir /s /q "%DEST%\mod-adr-ffmpeg" 2>nul
reg delete HKCU\Environment /v AUDACITY_MODULES_PATH /f >nul 2>nul
echo ADR Video removed.
pause
