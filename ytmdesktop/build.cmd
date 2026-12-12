@echo off
setlocal
cd /d "%~dp0"

if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Run build.cmd from an x64 Native Tools Command Prompt for Visual Studio.
    exit /b 1
)
set "WINMD=%WindowsSdkDir%UnionMetadata\%WindowsSDKVersion%Windows.winmd"
if not exist "%WINMD%" (
    echo Windows.winmd is missing. Install the Windows SDK matching this build environment.
    exit /b 1
)
set "DOTNETFX=%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319"
set "SOURCES=%CD%\src"
if not exist build\mods mkdir build\mods
pushd build
call :compile
set "BUILD_RESULT=%ERRORLEVEL%"
popd
exit /b %BUILD_RESULT%

:compile
lib /nologo /machine:x64 "/def:%SOURCES%\radio-trial\ViceHook.def" /out:ViceHook.lib || exit /b 1
cl /nologo /W4 /EHsc /std:c++17 /O2 /MT /LD "%SOURCES%\radio-trial\RadioTrial.cpp" ViceHook.lib /link /OUT:mods\zYTMusicRadioTrial.dll || exit /b 1
cl /nologo /W4 /EHsc /std:c++17 /O2 /MT "%SOURCES%\spatial-radio\SpatialAudio.cpp" /link /OUT:mods\YTMusicSpatialAudio.exe /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup xaudio2.lib mmdevapi.lib ole32.lib runtimeobject.lib || exit /b 1
"%DOTNETFX%\csc.exe" /nologo /warnaserror /target:winexe /optimize+ /platform:x64 /out:mods\YTMusicRadioMetadata.exe "/r:%WINMD%" "/r:%DOTNETFX%\System.Runtime.dll" "/r:%DOTNETFX%\System.Runtime.WindowsRuntime.dll" "/r:%DOTNETFX%\System.Runtime.InteropServices.WindowsRuntime.dll" "%SOURCES%\radio-trial\RadioDesktop.cs" || exit /b 1
copy /y "..\config\YTMusicRadio.ini" "mods\YTMusicRadio.ini" >nul || exit /b 1
copy /y "..\Configure Audio.cmd" "mods\Configure Audio.cmd" >nul || exit /b 1
start "" /wait "mods\YTMusicSpatialAudio.exe" --self-test-spatial
if errorlevel 1 exit /b 1
start "" /wait "mods\YTMusicRadioMetadata.exe" --self-test
exit /b %ERRORLEVEL%
