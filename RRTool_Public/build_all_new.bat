@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

rem Builds the hardened driver and the local EAC flag bypass in place.
rem The per-build seed is NOT regenerated: the shipped RRTool user-mode
rem binaries must keep matching the IOCTLs and device derivation.
rem The original build_driver.bat regenerates the seed and is not used here.

echo.
echo ============================================================
echo   ROB RUN - build hardened driver + bypass
echo ============================================================
echo.

echo [1/4] hardened kernel driver
cmd /c "%~dp03_src_driver\build_new.bat"
if errorlevel 1 goto fail

echo.
echo [2/4] deploy mapped images
copy /Y "%~dp03_src_driver\driver_new.sys" "%~dp01_run\driver.sys" >nul
copy /Y "%~dp03_src_driver\driver_new.sys" "%~dp01_run\kernel-mode.sys" >nul
if errorlevel 1 goto fail
for %%F in ("%~dp01_run\driver.sys" "%~dp01_run\kernel-mode.sys") do (
    echo   %%~nxF : %%~zF bytes
)

echo.
echo [3/4] local EAC flag bypass
cmd /c "%~dp05_src_bypass\build_bypass.bat"
if errorlevel 1 goto fail

echo.
echo [4/4] EAC extractor utility
set "MSBUILD=C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\amd64\MSBuild.exe"
set "EXTRACTOR=%~dp0..\Tools\Reverse\EAC-Extractor-Utility"
if not exist "%MSBUILD%" ( echo   [SKIP] MSBuild not found & goto done )
if not exist "%EXTRACTOR%\DecryptEACPayload.sln" ( echo   [SKIP] extractor source missing & goto done )
cmd /c ""%MSBUILD%" "%EXTRACTOR%\DecryptEACPayload.sln" /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v143 /m /nologo /v:minimal"
if errorlevel 1 goto fail

:done
echo.
echo BUILD_OK
echo   driver : 3_src_driver\driver_new.sys -^> 1_run\driver.sys, kernel-mode.sys
echo   bypass : 5_src_bypass\rr_bypass.exe
echo   tool   : ..\Tools\Reverse\EAC-Extractor-Utility\x64\Release\DecryptEACPayload.exe
exit /b 0

:fail
echo.
echo BUILD_FAIL
exit /b 1
