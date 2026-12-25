@echo off
setlocal
set "PILLAR_DEMO=training"
set "who=%~1"
if "%who%"=="" set "who=spider"
if not defined PILLAR_TRAINING set "PILLAR_TRAINING=%~dp0..\training\%who%"
if /i "%who%"=="matriarch" goto matriarch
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

rem She is too big for the lanes there. The Brood shows her in a street, beside the one that is worked out.
:matriarch
set "brood=%~dp0..\bin\Release-x64\TheBrood\TheBrood.exe"
if not exist "%brood%" (
    echo Build the target TheBrood in Release first.
    pause
    exit /b 1
)
set "newest="
for /f "delims=" %%f in ('dir /b /on "%PILLAR_TRAINING%\lesson_*.brain" 2^>nul') do set "newest=%%f"
if not defined newest (
    echo There is no training in %PILLAR_TRAINING% yet. Start "Train-Brain.cmd matriarch" first.
    pause
    exit /b 1
)
set "BROOD_ROOM=8"
set "BROOD_BRAIN=%PILLAR_TRAINING%\%newest%"
echo The one with real muscles walks with %newest%. Start this again for a newer one.
"%brood%"
exit /b %errorlevel%
