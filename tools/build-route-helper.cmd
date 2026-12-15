@echo off
rem Build the set-audio-route helper (same toolchain as build.cmd). Run from cmd.exe.
setlocal
cd /d "%~dp0.."

if not defined VCToolsInstallDir (
    for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    echo Run build-route-helper.cmd from an x64 Native Tools Command Prompt, or let it self-initialize vcvars64.
    exit /b 1
)

cl /nologo /W4 /EHsc /std:c++17 /O2 /MT "tools\set-audio-route.cpp" /Fe:build\set-audio-route.exe /link ole32.lib runtimeobject.lib mmdevapi.lib uuid.lib
exit /b %ERRORLEVEL%