@echo off
setlocal
cd /d "%~dp0"

if not exist engine\PitCrewEngine.exe (
    echo Pit Crew has not been built yet.
    echo Building with your existing MinGW GCC...
    call Build-Engine.bat
    if errorlevel 1 exit /b 1
)

start "Pit Crew C Bridge" /min "%~dp0engine\PitCrewEngine.exe"
timeout /t 2 /nobreak >nul
start "" "http://127.0.0.1:8765/"

echo Pit Crew is opening in your browser.
echo Keep the minimized Pit Crew C Bridge window running.
echo Close that minimized window to stop the simulation.
timeout /t 5
