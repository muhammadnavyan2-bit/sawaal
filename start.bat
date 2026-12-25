@echo off
rem Starts Sawaal and opens it in the browser.
cd /d "%~dp0"
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
if not exist build\sawaal.exe (
    echo Sawaal is not built yet. Double-click build.bat first.
    pause
    exit /b 1
)
start "" /min cmd /c "ping -n 3 127.0.0.1 >nul & start http://localhost:18080"
build\sawaal.exe
pause
