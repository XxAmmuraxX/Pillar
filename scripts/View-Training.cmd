@echo off
setlocal
set "PILLAR_DEMO=training"
set "who=%~1"
if "%who%"=="" set "who=spider"
if not defined PILLAR_TRAINING set "PILLAR_TRAINING=%~dp0..\training\%who%"
set "sandbox=%~dp0..\bin\Release-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" set "sandbox=%~dp0..\bin\Debug-x64\Sandbox\SandboxApp.exe"
if not exist "%sandbox%" (
    echo Build the Sandbox target in Release or Debug first.
    pause
    exit /b 1
)
echo Watching the training that writes to %PILLAR_TRAINING%
echo To watch another one, add its name, such as: View-Training.cmd dog
echo B push    L tear a leg off    G bumps    R start again    T slow motion    P pause    C camera back
echo Right mouse button look around    W A S D Q E fly    F1 hide the panel    Esc close
"%sandbox%"
exit /b %errorlevel%
