@echo off
setlocal
set "PILLAR_DEMO=people"
set "sandbox=%~dp0..\bin\Release-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" set "sandbox=%~dp0..\bin\Debug-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" (
    echo Build the Sandbox target in Release or Debug first.
    pause
    exit /b 1
)
echo Keys 1 to 6 pick a scene: a walk over stairs and stones, every motion side by side, a crowd, hits, swinging bags, and a boulder.
echo Arrow keys steer    Space jump    V wave    G lie down and get up    H hold a lantern    B show the bones
echo Right mouse button look around    W A S D fly    R again    T slow motion    Esc close
"%sandbox%"
exit /b %errorlevel%
