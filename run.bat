@echo off
setlocal
cd /d "%~dp0"
echo Checking CYT4BB7 project files...
python build.py --quick
if errorlevel 1 (
    echo Build failed. See the error above. No previous build was launched.
    pause
    exit /b 1
)
start "" "%~dp0simulator.exe" --project
if errorlevel 1 pause
