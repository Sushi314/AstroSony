@echo off
set "app=%~dp0build-hardware\Release\AstroSony.exe"
if not exist "%app%" set "app=%~dp0build\Release\AstroSony.exe"
if not exist "%app%" (
    echo AstroSony Release has not been built in build-hardware or build yet.
    echo See README.md for build instructions.
    pause
    exit /b 1
)
start "" "%app%"
