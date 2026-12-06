@echo off
rem Installs ADR Video for Audacity 3 for the current user (no admin needed).
setlocal
set "DEST=%APPDATA%\audacity\modules"

tasklist /fi "imagename eq Audacity.exe" | find /i "Audacity.exe" >nul && (
   echo Please close Audacity first, then run this again.
   pause
   exit /b 1
)

if not exist "%DEST%" mkdir "%DEST%"
copy /y "%~dp0mod-adr.dll" "%DEST%\" >nul || goto failed
xcopy /e /i /y /q "%~dp0mod-adr-ffmpeg" "%DEST%\mod-adr-ffmpeg\" >nul || goto failed
rem On Windows, Audacity 3 only looks for modules next to Audacity.exe and in
rem the folders listed in AUDACITY_MODULES_PATH.
setx AUDACITY_MODULES_PATH "%DEST%" >nul || goto failed

echo ADR Video installed to %DEST%
echo.
echo One-time setup:
echo   1. Start Audacity 3.7.9
echo   2. Edit ^> Preferences ^> Modules: set mod-adr to "Enabled", click OK
echo   3. Restart Audacity
echo Then open ADR Video from Tools ^> ADR Video.
pause
exit /b 0

:failed
echo Install failed.
pause
exit /b 1
