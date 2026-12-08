@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title ROB RUN - 1-Click Launch All (Driver + Overlay)

echo ==========================================================
echo   ROB RUN - 1-Click Launch All
echo   (Maps Driver, Starts Overlay)
echo ==========================================================
echo.

rem 1. Check if driver is mapped or map it
echo [1/2] Checking / mapping kernel driver...
call "%~dp0MAP-DRIVER.bat"

rem 2. Start overlay
echo [2/2] Starting overlay...
start "RRTool" "RobRunPort.exe"

echo.
echo [OK] Everything running!
exit /b 0
