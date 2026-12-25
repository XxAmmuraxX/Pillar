@echo off
setlocal
set "game=%~dp0..\bin\Release-x64\TheBrood\TheBrood.exe"
if not exist "%game%" set "game=%~dp0..\bin\Debug-x64\TheBrood\TheBrood.exe"
if not exist "%game%" (
    echo Build the TheBrood target in Release or Debug first.
    pause
    exit /b 1
)
echo Pick something from the menu. Best with headphones.
echo In the game: W A S D walk    Mouse look    Shift run    Ctrl crouch    Q and E lean    F use    T torch    Space jump    Esc back to the menu    F1 what everybody thinks
"%game%"
exit /b %errorlevel%
