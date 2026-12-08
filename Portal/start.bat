@echo off
setlocal
title SupplyWare Portal
cd /d "%~dp0"

where node >nul 2>nul
if errorlevel 1 ( echo Node.js 22.13 or newer is required: https://nodejs.org & pause & exit /b 1 )

if not exist node_modules (
  echo Installing dependencies...
  call npm install || ( pause & exit /b 1 )
)
if not exist web\dist\index.html (
  echo Building the website...
  call npm run build || ( pause & exit /b 1 )
)
if not exist .env if exist .env.example copy /y .env.example .env >nul

echo Starting the portal. On the very first start the admin password is printed below ^(only once^).
echo.
node server\index.js
echo.
echo Portal stopped.
pause
