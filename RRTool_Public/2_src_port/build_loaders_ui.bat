@echo off
setlocal
rem Rebuilds only PrestigeLoader.exe, PrestigeSpoofer.exe and PrestigeBundle.exe with the new HTML UI.
rem Output goes to out_ui\ so existing exes in 1_run\ and the project root are NOT overwritten.
rem Steps: node ui\build_ui.js (HTML from template) -> rc -> cl loader.cpp -> link (same flags as build_port.bat).
cd /d "%~dp0"

set "VS="
for %%P in (
    "C:\Program Files\Microsoft Visual Studio\18\Community"
    "C:\Program Files\Microsoft Visual Studio\18\Professional"
    "C:\Program Files\Microsoft Visual Studio\2022\Community"
    "C:\Program Files\Microsoft Visual Studio\2022\Professional"
) do if not defined VS if exist "%%~P\VC\Auxiliary\Build\vcvars64.bat" set "VS=%%~P"
if not defined VS ( echo [ERROR] vcvars64.bat not found - edit the VS detection above. & exit /b 1 )
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 ( echo VCVARS_FAIL & exit /b 1 )

set "WV2=%~dp0WebView2SDK"
if not exist "%WV2%\include\WebView2.h" ( echo [ERROR] WebView2 SDK missing under "%WV2%" & exit /b 1 )
for %%F in (RobRunPort.exe WebView2Loader.dll ..\1_run\kd2.exe ..\1_run\driver.sys) do (
    if not exist "%%F" ( echo [ERROR] payload missing: %%F & exit /b 1 )
)

where node >nul 2>nul || ( echo [ERROR] node.exe not found - needed for ui\build_ui.js & exit /b 1 )
node ui\build_ui.js || goto fail

if not exist out_ui mkdir out_ui
set "CXXFLAGS=/nologo /O2 /Zi /FS /D_CRT_SECURE_NO_WARNINGS /W3 /MT /EHsc"
set "LIBS=kernel32.lib user32.lib gdi32.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib shell32.lib version.lib winhttp.lib bcrypt.lib"
set "LFLAGS=/nologo /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA /DEBUG:FULL"

echo [1/3] PrestigeLoader.exe
rc /nologo /fo out_ui\loader_menu.res loader_menu.rc || goto fail
cl %CXXFLAGS% /DRR_MENU_ONLY /c /I "%WV2%\include" loader.cpp /Fo:out_ui\loader_menu.obj /Fd:out_ui\cl_menu.pdb || goto fail
link %LFLAGS% /PDB:out_ui\PrestigeLoader.pdb /OUT:out_ui\PrestigeLoader.exe out_ui\loader_menu.obj out_ui\loader_menu.res %LIBS% /LIBPATH:"%WV2%\lib\x64" WebView2LoaderStatic.lib || goto fail

echo [2/3] PrestigeSpoofer.exe
rc /nologo /fo out_ui\loader_spoofer.res loader_spoofer.rc || goto fail
cl %CXXFLAGS% /DRR_SPOOFER_ONLY /c /I "%WV2%\include" loader.cpp /Fo:out_ui\loader_spoofer.obj /Fd:out_ui\cl_spoofer.pdb || goto fail
link %LFLAGS% /PDB:out_ui\PrestigeSpoofer.pdb /OUT:out_ui\PrestigeSpoofer.exe out_ui\loader_spoofer.obj out_ui\loader_spoofer.res %LIBS% /LIBPATH:"%WV2%\lib\x64" WebView2LoaderStatic.lib || goto fail

echo [3/3] PrestigeBundle.exe
rc /nologo /fo out_ui\loader.res loader.rc || goto fail
cl %CXXFLAGS% /c /I "%WV2%\include" loader.cpp /Fo:out_ui\loader.obj /Fd:out_ui\cl_bundle.pdb || goto fail
link %LFLAGS% /PDB:out_ui\PrestigeBundle.pdb /OUT:out_ui\PrestigeBundle.exe out_ui\loader.obj out_ui\loader.res %LIBS% /LIBPATH:"%WV2%\lib\x64" WebView2LoaderStatic.lib || goto fail

echo.
echo BUILD_OK  -^>  %~dp0out_ui\PrestigeLoader.exe, PrestigeSpoofer.exe, PrestigeBundle.exe
exit /b 0

:fail
echo BUILD_FAIL
exit /b 1
