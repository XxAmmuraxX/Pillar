@echo off
setlocal
set "PILLAR_DEMO=physics"
set "sandbox=%~dp0..\bin\Release-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" set "sandbox=%~dp0..\bin\Debug-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" (
    echo Build the Sandbox target in Release or Debug first.
    pause
    exit /b 1
)
echo Left mouse button shoot    Right mouse button look around    W A S D fly    1 to 5 scenes    Space more shapes    R again    T slow motion    Esc close
"%sandbox%"
exit /b %errorlevel%
