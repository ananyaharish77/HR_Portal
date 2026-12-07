@echo off
rem Starts the server. Run from the HR_Portal folder. Press Ctrl+C to stop (tickets are saved).
if not exist build\hrtriage.exe call build.bat
build\hrtriage.exe %*
