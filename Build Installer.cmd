@echo off
setlocal
cd /d "%~dp0"
title Spotify Radio - One-click installer build
echo.
echo Building Spotify Radio installer...
echo The verified Node.js runtime is provided automatically.
echo Visual Studio C++ x64 tools and the Windows SDK are required.
echo.
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0installer\Build.ps1"
set "RESULT=%ERRORLEVEL%"
echo.
if not "%RESULT%"=="0" (
    echo BUILD FAILED - exit code %RESULT%.
    echo Review the error above. Do not use an older installer as this build.
) else (
    echo BUILD COMPLETE
    echo Installer: "%~dp0installer\dist\SpotifyRadioSetup.exe"
    echo Distribute the EXE, not the source builder.
)
echo.
pause
exit /b %RESULT%
