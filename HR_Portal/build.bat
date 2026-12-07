@echo off
rem Windows build (no make needed). Requires gcc on PATH: run "gcc --version" to check.
if not exist build mkdir build

set CORE=src\scoring.c src\heap.c src\hashtable.c src\validators.c src\persistence.c src\ticket_service.c src\scenarios.c src\auth.c src\json_out.c
set FLAGS=-std=gnu11 -O2 -Wall -Wextra -Isrc

echo Building web server...
gcc %FLAGS% -o build\hrtriage.exe %CORE% src\routes.c src\main.c -lws2_32
if errorlevel 1 goto fail

echo Building console version...
gcc %FLAGS% -o build\hrconsole.exe %CORE% src\console_main.c -lws2_32
if errorlevel 1 goto fail

echo.
echo BUILD OK:  build\hrtriage.exe   build\hrconsole.exe
exit /b 0

:fail
echo.
echo BUILD FAILED. Is gcc installed and on your PATH?  Try: gcc --version
exit /b 1
