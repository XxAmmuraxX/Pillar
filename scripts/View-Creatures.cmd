@echo off
setlocal
set "PILLAR_DEMO=creatures"
set "sandbox=%~dp0..\bin\Release-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" set "sandbox=%~dp0..\bin\Debug-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" (
    echo Build the Sandbox target in Release or Debug first.
    pause
    exit /b 1
)
echo Keys 1 to 8 pick a scene: a path with obstacles, a crowd, climbing, knocking over, flat games, motors, muscles with a trained brain, and a street made solid.
echo Arrow keys steer    L tear off a leg    B blast    Left mouse button shoot    Right mouse button look around    W A S D fly    R again    T slow motion    Esc close
"%sandbox%"
exit /b %errorlevel%
