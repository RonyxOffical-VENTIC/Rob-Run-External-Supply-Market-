@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title ROB RUN - update overlay binaries

net session >nul 2>&1
if errorlevel 1 (
  echo Requesting administrator rights...
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)

echo Stopping running overlay / console...
taskkill /F /IM RobRunPort.exe >nul 2>&1
taskkill /F /IM PrestigeConsole.exe >nul 2>&1
timeout /t 1 /nobreak >nul

set "SRC=%~dp0..\2_src_port"
echo Copying rebuilt binaries...
for %%F in (RobRunPort.exe PrestigeLoader.exe PrestigeSpoofer.exe PrestigeBundle.exe PrestigeChecker.exe) do (
  copy /Y "%SRC%\%%F" "%~dp0%%F" >nul
  copy /Y "%SRC%\%%F" "%~dp0..\%%F" >nul
)

echo.
echo UPDATE OK. Start PrestigeConsole.exe again.
pause
