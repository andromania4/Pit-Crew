@echo off
taskkill /F /IM PitCrewEngine.exe >nul 2>nul
if errorlevel 1 (
    echo Pit Crew is not currently running.
) else (
    echo Pit Crew has been stopped.
)
pause
