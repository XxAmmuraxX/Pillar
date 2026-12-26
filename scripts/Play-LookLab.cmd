@echo off
setlocal
set "lab=%~dp0..\bin\Release-x64\LookLab\LookLab.exe"
if not exist "%lab%" set "lab=%~dp0..\bin\Debug-x64\LookLab\LookLab.exe"
if not exist "%lab%" (
    echo Build the LookLab target in Release or Debug first.
    pause
    exit /b 1
)
echo The look lab: five places for judging the light. You can leave it open while somebody works on the engine.
echo   W A S D and right mouse   walk and look          F5 to F9   the five places
echo   B   before or now         V   both at once       1 to 9     views that always stay the same
echo   T   torch                 F   walk or fly        P          save what you see, to talk about it
echo   L   X-ray for the light   K   hold its spot      C          next kind of shadows
echo   H   hide the panel        Esc leave              The panel has everything else.
"%lab%"
exit /b %errorlevel%
