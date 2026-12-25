@echo off
rem Builds Sawaal with the MSYS2 UCRT64 tools.
cd /d "%~dp0"
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
cmake -S . -B build -G Ninja || goto failed
cmake --build build || goto failed
ctest --test-dir build --output-on-failure || goto failed
echo.
echo Sawaal is ready. Double-click start.bat to open it.
pause
exit /b 0
:failed
echo.
echo The build stopped. The reason is in the lines above.
pause
exit /b 1
