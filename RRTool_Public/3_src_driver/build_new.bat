@echo off
setlocal
cd /d "%~dp0"

set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul
if errorlevel 1 ( echo VCVARS_FAIL & exit /b 1 )

set "WSDK=C:\Program Files (x86)\Windows Kits\10"
set "SDK=10.0.26100.0"
set "INC_KM=%WSDK%\Include\%SDK%\km"
set "INC_SH=%WSDK%\Include\%SDK%\shared"
set "INC_CRT=%WSDK%\Include\%SDK%\km\crt"
set "LIB_KM=%WSDK%\Lib\%SDK%\km\x64"

if not exist "%INC_KM%\ntifs.h" ( echo NTIFS_MISSING & exit /b 1 )

echo [1/2] compile
cl /c /nologo /W3 /O2 /D_WIN64 /D_AMD64_ /DAMD64 /DNDEBUG /MT /GS- /Zc:wchar_t /Zc:forScope /GR- ^
  /I"%INC_KM%" /I"%INC_SH%" /I"%INC_CRT%" /kernel ^
  /Fo"sc_drv_new.obj" sc_drv_new.c
if errorlevel 1 ( echo COMPILE_FAIL & exit /b 1 )

echo [2/2] link
link /OUT:"driver_new.sys" /NOLOGO /NODEFAULTLIB ^
  /LIBPATH:"%LIB_KM%" ntoskrnl.lib hal.lib wdmsec.lib ^
  /SUBSYSTEM:NATIVE /DRIVER /ENTRY:DriverEntry /MACHINE:X64 /KERNEL sc_drv_new.obj
if errorlevel 1 ( echo LINK_FAIL & exit /b 1 )

echo BUILD_OK
