@echo off
setlocal
set "game=%~dp0..\bin\Release-x64\TheBrood\TheBrood.exe"
if not exist "%game%" set "game=%~dp0..\bin\Debug-x64\TheBrood\TheBrood.exe"
if not exist "%game%" (
    echo Build the TheBrood target in Release or Debug first.
    pause
    exit /b 1
)
echo Pick something from the menu. Begin with "Move her yourself".
echo The panel in the corner lists the keys of each scene. In all of them:
echo   X  X-ray: shows what the systems do        Z    slow motion
echo   F1 hides the panel                         Esc  back to the menu
"%game%"
exit /b %errorlevel%
