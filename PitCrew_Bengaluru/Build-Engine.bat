@echo off
setlocal
cd /d "%~dp0"

where gcc >nul 2>nul
if errorlevel 1 (
    echo ERROR: GCC was not found in PATH.
    echo This project uses your existing MinGW GCC installation.
    pause
    exit /b 1
)

if not exist engine mkdir engine

echo Building Pit Crew with MinGW GCC...
gcc -std=c11 -Wall -Wextra -Wpedantic -O2 src\web_api.c src\simulation.c src\structures.c src\graph.c src\spatial.c -o engine\PitCrewEngine.exe -lws2_32
if errorlevel 1 (
    echo.
    echo BUILD FAILED. Read the compiler message above.
    pause
    exit /b 1
)

echo.
echo BUILD SUCCESSFUL: engine\PitCrewEngine.exe
echo No Node.js, npm, Electron, or Emscripten was used.
pause
