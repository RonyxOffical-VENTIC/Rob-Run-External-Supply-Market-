@echo off
setlocal
rem Build the standalone keyless "loader colin.exe" and its embedded keyless overlay.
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
    exit /b 1
)
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 ( echo VCVARS_FAIL & exit /b 1 )

set "WV2=%~dp0WebView2SDK"
if not exist "%WV2%\include\WebView2.h" (
    echo [ERROR] WebView2 SDK missing under "%WV2%"
    exit /b 1
)

set "CFLAGS=/nologo /O2 /Zi /FS /GS /D_CRT_SECURE_NO_WARNINGS /W3 /MT"
set "CXXFLAGS=/nologo /O2 /Zi /FS /D_CRT_SECURE_NO_WARNINGS /W3 /MT /EHsc"

echo [1/4] rr_esp.c (no-key overlay)
cl %CFLAGS% /c rr_esp.c /Fo:rr_esp_colin.obj || goto fail
if not exist rr_game.obj cl %CFLAGS% /c rr_game.c /Fo:rr_game.obj || goto fail
if not exist rr_mem.obj cl %CFLAGS% /c rr_mem.c /Fo:rr_mem.obj || goto fail
if not exist rr_unity.obj cl %CFLAGS% /c rr_unity.c /Fo:rr_unity.obj || goto fail
if not exist rr_chain.obj cl %CFLAGS% /c rr_chain.c /Fo:rr_chain.obj || goto fail
if not exist rr_draw.obj cl %CFLAGS% /c rr_draw.c /Fo:rr_draw.obj || goto fail
if not exist rr_aim.obj cl %CFLAGS% /c rr_aim.c /Fo:rr_aim.obj || goto fail
if not exist rr_los_geom.obj cl %CFLAGS% /c rr_los_geom.c /Fo:rr_los_geom.obj || goto fail
if not exist rr_los_capture.obj cl %CFLAGS% /c rr_los_capture.c /Fo:rr_los_capture.obj || goto fail
if not exist rr_los_runtime.obj cl %CFLAGS% /c rr_los_runtime.c /Fo:rr_los_runtime.obj || goto fail
if not exist rr_los.obj cl %CFLAGS% /c rr_los.c /Fo:rr_los.obj || goto fail
if not exist gpu.obj cl %CXXFLAGS% /c /I "%WV2%\include" gpu.cpp /Fo:gpu.obj || goto fail
if not exist menu_webview.obj cl %CXXFLAGS% /c /I "%WV2%\include" menu_webview.cpp /Fo:menu_webview.obj || goto fail
if not exist rr_sky.obj cl %CXXFLAGS% /c rr_sky.cpp /Fo:rr_sky.obj || goto fail
if not exist rr_spawn.obj cl %CFLAGS% /c rr_spawn.c /Fo:rr_spawn.obj || goto fail
if not exist rr_nodescan.obj cl %CFLAGS% /c rr_nodescan.c /Fo:rr_nodescan.obj || goto fail
if not exist rr_classscan.obj cl %CFLAGS% /c rr_classscan.c /Fo:rr_classscan.obj || goto fail
if not exist rr_find.obj cl %CFLAGS% /c rr_find.c /Fo:rr_find.obj || goto fail
rc /nologo /fo app.res app.rc || goto fail

echo [2/4] RobRunPort_colin.exe
link /nologo /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA /OUT:RobRunPort_colin.exe ^
  rr_esp_colin.obj rr_game.obj rr_mem.obj rr_unity.obj rr_chain.obj rr_draw.obj rr_aim.obj ^
  rr_los_geom.obj rr_los_capture.obj rr_los_runtime.obj rr_los.obj rr_spawn.obj ^
  rr_nodescan.obj rr_classscan.obj rr_find.obj ^
  gpu.obj menu_webview.obj rr_sky.obj app.res ^
  kernel32.lib user32.lib gdi32.lib comctl32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib shell32.lib ^
  d3d11.lib dxgi.lib d2d1.lib dwrite.lib dcomp.lib d3dcompiler.lib dbghelp.lib winhttp.lib bcrypt.lib ^
  /LIBPATH:"%WV2%\lib\x64" WebView2Loader.dll.lib || goto fail

if not exist WebView2Loader.dll copy /Y "%WV2%\lib\x64\WebView2Loader.dll" . >nul

echo [3/4] loader_colin resources + compile
rc /nologo /fo loader_colin.res loader_colin.rc || goto fail
cl %CXXFLAGS% /c /I "%WV2%\include" loader.cpp /Fo:loader_colin.obj || goto fail

echo [4/4] link "loader colin.exe"
link /nologo /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA /OUT:"loader colin.exe" ^
  loader_colin.obj loader_colin.res ^
  kernel32.lib user32.lib gdi32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib shell32.lib version.lib winhttp.lib bcrypt.lib ^
  /LIBPATH:"%WV2%\lib\x64" WebView2LoaderStatic.lib || goto fail

copy /Y RobRunPort_colin.exe ..\1_run\RobRunPort_colin.exe >nul
copy /Y RobRunPort_colin.exe ..\RobRunPort_colin.exe >nul
copy /Y "RobRunPort_colin.exe" "..\1_run\RobRunPort_colin.exe" >nul
copy /Y "RobRunPort_colin.exe" "..\RobRunPort_colin.exe" >nul
copy /Y "loader colin.exe" "..\1_run\loader colin.exe" >nul
copy /Y "loader colin.exe" "..\loader colin.exe" >nul
if exist RobRunPort_colin.exe (
    copy /Y RobRunPort_colin.exe ..\1_run\RobRunPort_colin.exe >nul
    copy /Y RobRunPort_colin.exe ..\RobRunPort_colin.exe >nul
)
echo [5/6] loader_console resources + compile
rc /nologo /fo loader_console.res loader_console.rc || goto fail
cl %CXXFLAGS% /DRR_CONSOLE_MODE /c loader.cpp /Fo:loader_console.obj || goto fail

echo [6/6] link PrestigeConsole.exe
link /nologo /SUBSYSTEM:CONSOLE /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA /OUT:PrestigeConsole.exe ^
  loader_console.obj loader_console.res ^
  kernel32.lib user32.lib gdi32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib shell32.lib version.lib winhttp.lib bcrypt.lib || goto fail

copy /Y PrestigeConsole.exe ..\1_run\PrestigeConsole.exe >nul
copy /Y PrestigeConsole.exe ..\PrestigeConsole.exe >nul
echo BUILD_OK  ->  loader colin.exe + PrestigeConsole.exe
exit /b 0

:fail
echo BUILD_FAIL
exit /b 1
