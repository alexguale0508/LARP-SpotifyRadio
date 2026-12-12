@echo off
setlocal
cd /d "%~dp0"
title YouTube Music Radio for LARP - Audio check
echo YouTube Music Radio 1.2.0-alpha.2
echo.
if not exist "YTMusicSpatialAudio.exe" goto missing
if not exist "YTMusicRadioMetadata.exe" goto missing
if not exist "YTMusicRadio.ini" goto missing
if exist "SpotifyRadioTrial.dll" goto conflict
if exist "zSpotifyRadioTrial.dll" goto conflict
tasklist /NH /FI "IMAGENAME eq larp.exe" 2>nul | findstr /I /B /C:"larp.exe" >nul
if not errorlevel 1 goto running
echo Keep LARP closed. Play a track locally in YouTube Music Desktop App.
echo In Windows Settings ^> System ^> Sound ^> Volume mixer, route just
echo YTMDesktop to a separate, inaudible output. Leave the app unmuted.
echo Keep your usual speakers or headphones as the Windows default.
echo This saves the detected output in YTMusicRadio.ini. It does not
echo change Windows routing. A short left-to-right preview will play.
echo.
choice /C YN /N /M "Is the direct music inaudible and the track still playing? [Y/N] "
if not "%errorlevel%"=="1" exit /b 2
start "" /wait ".\YTMusicSpatialAudio.exe" --confirm-silent-route
if not "%errorlevel%"=="0" goto route
echo Alternate output saved. Checking Windows media controls...
start "" /wait ".\YTMusicRadioMetadata.exe" --check-player
if "%errorlevel%"=="0" goto controls
if "%errorlevel%"=="1" goto titles
echo No matching Windows session or window title. Audio can still work.
echo Try turning on Enhanced media service in YTMDesktop and restart it.
goto preview
:titles
echo Window titles detected. Pause/resume needs a Windows media session.
goto preview
:controls
echo YTMDesktop Windows media session detected.
:preview
echo Testing live audio for about seven seconds...
start "" /wait ".\YTMusicSpatialAudio.exe" --test-playback
if not "%errorlevel%"=="0" goto audio
echo Audio was captured and submitted to the main output.
echo If you heard it pan left to right, start LARP and select the WKTT slot.
echo If you heard nothing, check your Windows default output and volume.
pause
exit /b 0
:running
echo Close LARP before configuring audio.
goto failed
:conflict
echo Uninstall Spotify Radio using its original uninstaller first.
goto failed
:missing
echo Keep this file next to both YTMusic helpers and YTMusicRadio.ini.
goto failed
:route
echo Could not confirm a single alternate output. Is the desktop app
echo playing locally on a separate, non-default device?
goto detail
:audio
echo Playback test did not finish. A stage= line identifies a Windows
echo audio API error. If there is no stage error, check that the track
echo is still playing. Keep this log before starting LARP or retrying.
:detail
if exist "YTMusicSpatialAudio.log" type "YTMusicSpatialAudio.log"
:failed
echo See README.md in the extracted package for troubleshooting.
pause
exit /b 1
