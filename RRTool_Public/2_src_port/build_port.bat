@echo off
setlocal
rem Build the ROB RUN overlay and its embedded menu resource.
rem Output: RobRunPort.exe in this folder. WebView2Loader.dll is copied here
rem when missing; the WebView2 Runtime is a separate runtime dependency.
cd /d "%~dp0"

set "VS="
for %%P in (
    "C:\Program Files\Microsoft Visual Studio\18\Community"
    "C:\Program Files\Microsoft Visual Studio\18\Professional"
    "C:\Program Files\Microsoft Visual Studio\2022\Community"
    "C:\Program Files\Microsoft Visual Studio\2022\Professional"
) do if not defined VS if exist "%%~P\VC\Auxiliary\Build\vcvars64.bat" set "VS=%%~P"
if not defined VS (
    echo [ERROR] vcvars64.bat not found - edit the VS detection above.
    pause
    exit /b 1
)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 ( echo VCVARS_FAIL & exit /b 1 )

set "WV2=%~dp0WebView2SDK"
if not exist "%WV2%\include\WebView2.h" (
    echo [ERROR] WebView2 SDK missing under "%WV2%"
    pause
    exit /b 1
)

set "CFLAGS=/nologo /O2 /Zi /FS /GS /D_CRT_SECURE_NO_WARNINGS /W3 /MT"
set "CXXFLAGS=/nologo /O2 /Zi /FS /D_CRT_SECURE_NO_WARNINGS /W3 /MT /EHsc"

rem The menu is embedded as a binary resource, so a syntax error in it ships
rem quietly and the menu just will not open. Gate it here when node exists.
where node >nul 2>nul
if %errorlevel%==0 (
    node check_menu.js || goto fail
) else (
    echo [WARN] node not found - menu.html not syntax checked
)

echo [1/9] rr_esp.c
cl %CFLAGS% /c rr_esp.c /Fo:rr_esp.obj || goto fail
echo [2/9] rr_game.c
cl %CFLAGS% /c rr_game.c /Fo:rr_game.obj || goto fail
echo [3/9] rr_mem.c
cl %CFLAGS% /c rr_mem.c /Fo:rr_mem.obj || goto fail
echo [4/9] rr_unity.c
cl %CFLAGS% /c rr_unity.c /Fo:rr_unity.obj || goto fail
echo [5/9] rr_chain.c
cl %CFLAGS% /c rr_chain.c /Fo:rr_chain.obj || goto fail
echo [6/9] rr_draw.c
cl %CFLAGS% /c rr_draw.c /Fo:rr_draw.obj || goto fail
cl %CFLAGS% /c rr_aim.c /Fo:rr_aim.obj || goto fail
cl %CFLAGS% /c rr_los_geom.c /Fo:rr_los_geom.obj || goto fail
cl %CFLAGS% /c rr_los_capture.c /Fo:rr_los_capture.obj || goto fail
cl %CFLAGS% /c rr_los_runtime.c /Fo:rr_los_runtime.obj || goto fail
cl %CFLAGS% /c rr_los.c /Fo:rr_los.obj || goto fail
echo [7/9] gpu.cpp + menu_webview.cpp + rr_sky.cpp
cl %CXXFLAGS% /c /I "%WV2%\include" gpu.cpp /Fo:gpu.obj || goto fail
cl %CXXFLAGS% /c /I "%WV2%\include" menu_webview.cpp /Fo:menu_webview.obj || goto fail
cl %CXXFLAGS% /c rr_sky.cpp /Fo:rr_sky.obj || goto fail
echo [8/9] rr_spawn.c rr_nodescan.c rr_classscan.c + rr_find.c
cl %CFLAGS% /c rr_spawn.c /Fo:rr_spawn.obj || goto fail
cl %CFLAGS% /c rr_nodescan.c /Fo:rr_nodescan.obj || goto fail
cl %CFLAGS% /c rr_classscan.c /Fo:rr_classscan.obj || goto fail
cl %CFLAGS% /c rr_find.c /Fo:rr_find.obj || goto fail
echo [9/9] resources + link
rc /nologo /fo app.res app.rc || goto fail
link /nologo /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA /DEBUG:FULL /PDB:RobRunPort.pdb /MAP:RobRunPort.map /OUT:payloads\RobRunPort.bin ^
  rr_esp.obj rr_game.obj rr_mem.obj rr_unity.obj rr_chain.obj rr_draw.obj rr_aim.obj ^
  rr_los_geom.obj rr_los_capture.obj rr_los_runtime.obj rr_los.obj rr_spawn.obj ^
 rr_nodescan.obj rr_classscan.obj rr_find.obj ^
  gpu.obj menu_webview.obj rr_sky.obj app.res ^
  kernel32.lib user32.lib gdi32.lib comctl32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib shell32.lib ^
  d3d11.lib dxgi.lib d2d1.lib dwrite.lib dcomp.lib d3dcompiler.lib dbghelp.lib winhttp.lib bcrypt.lib ^
  /LIBPATH:"%WV2%\lib\x64" WebView2Loader.dll.lib || goto fail

if not exist WebView2Loader.dll copy /Y "%WV2%\lib\x64\WebView2Loader.dll" . >nul
if exist payloads\RobRunPort.bin copy /Y payloads\RobRunPort.bin ..\2_src_supplyware\payloads\RobRunPort.bin >nul

echo [10/11] SupplyWare.RobRun.exe
rem The nested builds call vcvars64.bat again, which moves the working
rem directory of this cmd process. Call absolutely and restore the directory,
rem or the next step is looked up in the wrong folder.
call "%~dp0..\2_src_supplyware\build.bat" || goto fail
cd /d "%~dp0"

echo [11/11] PrestigeChecker.exe
call "%~dp0build_checker.bat" || goto fail
cd /d "%~dp0"

echo.
echo BUILD_OK  -^>  SupplyWare.RobRun.exe + PrestigeChecker.exe
exit /b 0

:fail
echo BUILD_FAIL
exit /b 1