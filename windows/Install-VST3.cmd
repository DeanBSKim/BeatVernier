@echo off
setlocal EnableExtensions DisableDelayedExpansion
if not defined LOCALAPPDATA goto failed
set "root=%LOCALAPPDATA%\Programs\Common\VST3"
set "bundle=%root%\BeatVernier.vst3"
set "bin=Contents\x86_64-win"
set "src=%~dp0BeatVernier.vst3\%bin%\BeatVernier.vst3"
if not exist "%src%" (
  echo Extract the entire ZIP first and run this file next to BeatVernier.vst3.
  goto failed
)
set "target=%bundle%\%bin%\BeatVernier.vst3"
if not exist "%bundle%" goto fresh
if not exist "%target%" goto failed
set "backup=%LOCALAPPDATA%\BeatVernier\Backups\%RANDOM%-%RANDOM%"
mkdir "%backup%" || goto failed
copy /b "%target%" "%backup%\BeatVernier.vst3.bak" >nul || goto failed
echo Backup saved in "%backup%"
goto install
:fresh
mkdir "%bundle%\%bin%" || goto failed
:install
copy /y /b "%src%" "%target%" >nul || goto failed
echo Installed. Add the following path to REAPER Preferences - Plug-ins - VST:
echo "%root%"
echo Keep existing paths, then select Re-scan.
pause
exit /b 0
:failed
echo Installation stopped.
pause
exit /b 1
