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
echo Keys 1 to 9 and 0 pick a scene. 6 to 0 each show one ability: thin walls, touches, lines and blasts, small steps, physics while the picture is drawn.
echo Left mouse button shoot    Right mouse button look around    W A S D fly    B blast    Space more shapes    R again    T slow motion    Esc close
"%sandbox%"
exit /b %errorlevel%
