@echo off
setlocal
set "PILLAR_DEMO=walk"
set "sandbox=%~dp0..\bin\Release-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" set "sandbox=%~dp0..\bin\Debug-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" (
    echo Build the Sandbox target in Release or Debug first.
    pause
    exit /b 1
)
echo Keys 1 to 3 pick a scene: playground, street, crowd. Whoever you leave alone for a while walks round by themself.
echo W A S D walk    Shift run    Space jump    C crouch    Right mouse button look around    Mouse wheel closer    V own eyes    R again    Esc close
"%sandbox%"
exit /b %errorlevel%
