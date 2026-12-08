@echo off
setlocal
cd /d "%~dp0"

set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" ( echo VCVARS_MISSING & exit /b 1 )
call "%VCVARS%" >nul
if errorlevel 1 ( echo VCVARS_FAIL & exit /b 1 )

echo [1/2] compile
cl /nologo /O2 /W3 /MT /D_CRT_SECURE_NO_WARNINGS /Fo:rr_bypass.obj /c rr_bypass.c
if errorlevel 1 ( echo COMPILE_FAIL & exit /b 1 )
cl /nologo /O2 /W3 /MT /D_CRT_SECURE_NO_WARNINGS /Fo:main.obj /c main.c
if errorlevel 1 ( echo COMPILE_FAIL & exit /b 1 )

echo [2/2] link
link /nologo /SUBSYSTEM:CONSOLE /MACHINE:X64 /OUT:rr_bypass.exe ^
  rr_bypass.obj main.obj kernel32.lib advapi32.lib user32.lib
if errorlevel 1 ( echo LINK_FAIL & exit /b 1 )

echo BUILD_OK -^> rr_bypass.exe
