@echo off
setlocal
cd /d "%~dp0"
if not exist "..\build\mods\YTMusicSpatialAudio.exe" (
 echo Build the parent project's mod files first.
 exit /b 1
)
set "CSC=%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if exist "%VSINSTALLDIR%MSBuild\Current\Bin\Roslyn\csc.exe" set "CSC=%VSINSTALLDIR%MSBuild\Current\Bin\Roslyn\csc.exe"
"%CSC%" /nologo /codepage:65001 /target:winexe /platform:x64 /optimize+ /out:..\build\YTMusicRadioSetup.exe /win32manifest:Setup.manifest /win32icon:art\station.ico ^
 /r:System.dll /r:System.Core.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll ^
 /resource:art\station.png,station.png /resource:art\station.tile,station.tile ^
 /resource:..\build\mods\YTMusicSpatialAudio.exe,YTMusicSpatialAudio.exe ^
 /resource:..\build\mods\YTMusicRadioMetadata.exe,YTMusicRadioMetadata.exe ^
 /resource:..\build\mods\zYTMusicRadioTrial.dll,zYTMusicRadioTrial.dll ^
 /resource:..\build\mods\YTMusicRadio.ini,YTMusicRadio.ini ^
 "/resource:..\build\mods\Configure Audio.cmd,Configure Audio.cmd" Engine.cs Artwork.cs Setup.cs
exit /b %errorlevel%
