@echo off
setlocal
set "PILLAR_DEMO=matriarch"
set "sandbox=%~dp0..\bin\Release-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" set "sandbox=%~dp0..\bin\Debug-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" (
    echo Build the Sandbox target in Release or Debug first.
    pause
    exit /b 1
)
echo F1 panel    G print    T three colours    H street    Arrows turn    W/S nearer and farther    R reset    Esc close
"%sandbox%"
exit /b %errorlevel%
