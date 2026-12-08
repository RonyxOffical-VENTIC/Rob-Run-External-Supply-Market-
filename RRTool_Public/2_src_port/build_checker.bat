@echo off
setlocal
cd /d "%~dp0"

echo ==========================================================
echo   Building Prestige Checker
echo ==========================================================

set "VS="
for %%P in (
    "C:\Program Files\Microsoft Visual Studio\18\Community"
    "C:\Program Files\Microsoft Visual Studio\18\Professional"
    "C:\Program Files\Microsoft Visual Studio\2022\Community"
    "C:\Program Files\Microsoft Visual Studio\2022\Professional"
) do if not defined VS if exist "%%~P\VC\Auxiliary\Build\vcvars64.bat" set "VS=%%~P"
if not defined VS (
    echo [ERROR] vcvars64.bat not found - check Visual Studio installation.
    pause
    exit /b 1
)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 ( echo [ERROR] VCVARS_FAIL & exit /b 1 )

set "WV2=%~dp0WebView2SDK"
if not exist "%WV2%\include\WebView2.h" (
    echo [ERROR] WebView2 SDK missing under "%WV2%"
    pause
    exit /b 1
)

set "CXXFLAGS=/nologo /O2 /Zi /FS /D_CRT_SECURE_NO_WARNINGS /W3 /MT /EHsc"

echo [1/3] Compiling resources (checker.rc)...
if exist dControl.exe (
  rc /nologo /fo checker.res checker.rc || goto fail
) else (
  echo [WARN] dControl.exe missing - building checker without embedded dControl payload.
  rc /nologo /fo checker.res checker_nodef.rc || goto fail
)

echo [2/3] Compiling C++ source (checker.cpp)...
cl %CXXFLAGS% /c /I "%WV2%\include" checker.cpp /Fo:checker.obj || goto fail

echo [3/3] Linking PrestigeChecker.exe...
link /nologo /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA /DEBUG:FULL /PDB:PrestigeChecker.pdb /MAP:PrestigeChecker.map /OUT:PrestigeChecker.exe ^
  checker.obj checker.res ^
  kernel32.lib user32.lib gdi32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib shell32.lib version.lib winhttp.lib bcrypt.lib ^
  /LIBPATH:"%WV2%\lib\x64" WebView2LoaderStatic.lib || goto fail

echo.
echo Deploying PrestigeChecker.exe to distributions...
if exist PrestigeChecker.exe (
    copy /Y PrestigeChecker.exe "..\1_run\PrestigeChecker.exe" >nul
    copy /Y PrestigeChecker.exe "..\PrestigeChecker.exe" >nul
    copy /Y PrestigeChecker.exe "..\..\PrestigeChecker.exe" >nul
    echo [SUCCESS] Copied to:
    echo   - RRTool_Public\2_src_port\PrestigeChecker.exe
    echo   - RRTool_Public\1_run\PrestigeChecker.exe
    echo   - RRTool_Public\PrestigeChecker.exe
    echo   - RRTool\PrestigeChecker.exe
)

echo.
echo ==========================================================
echo   BUILD OK -^> PrestigeChecker.exe
echo ==========================================================
exit /b 0

:fail
echo.
echo [FAIL] Build failed!
exit /b 1
