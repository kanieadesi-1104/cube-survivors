@echo off
setlocal
set "GAME=%~dp0Build\WindowsDemo\CubeSurvivors.exe"
if not exist "%GAME%" set "GAME=%~dp0Build\WindowsDemo\UE5_RogueliteDemo.exe"
if not exist "%GAME%" (
    echo Cube Survivors is not installed. See docs\development.md.
    exit /b 1
)
start "Cube Survivors" "%GAME%" %*
