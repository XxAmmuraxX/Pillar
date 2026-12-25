@echo off
setlocal
set "trainer=%~dp0..\bin\Release-x64\TrainBrain\TrainBrain.exe"
if not exist "%trainer%" (
    echo Build the TrainBrain target in Release first.
    pause
    exit /b 1
)
set "who=%~1"
if "%who%"=="" set "who=spider"
if /i "%who%"=="person" (
    echo Teaches people to keep their balance. This takes several hours and uses most of the processor.
    echo The results go into the folder training.
) else if /i "%who%"=="matriarch" (
    echo Teaches the giant of The Brood to walk with real muscles. This takes about an hour and uses most of the processor.
    echo Start "View-Training.cmd matriarch" to watch. The results go into the folder training.
) else (
    echo Teaches the %who% to walk. This takes 10 to 20 minutes and uses half of the processor.
    echo Start "View-Training.cmd %who%" to watch. The results go into the folder training.
)
cd /d "%~dp0.."
"%trainer%" %who% %2 %3 %4 %5 %6 %7 %8 %9
pause
