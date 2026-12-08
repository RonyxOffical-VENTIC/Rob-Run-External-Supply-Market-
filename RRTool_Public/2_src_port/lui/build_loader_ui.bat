@echo off
setlocal enabledelayedexpansion
rem Build the ImGui loader shell. Output: SupplyLoaderUI.exe in this folder.
rem
rem This is the loader front end only: it authenticates nothing and extracts no
rem payload. The WebView2 loader (..\build_port.bat) is untouched.
rem
rem imgui\ and src\ are the AVETRA fork, kept in its own directory shape
rem because its sources include each other through "../src/..." paths. Only
rem AVETRA's support code is here; its app, tabs and KeyAuth layer are not.
rem The fork needs C++20 (std::unordered_map::contains) and /utf-8 (icon glyphs).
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

if not exist "imgui\imgui.cpp" ( echo [ERROR] imgui\ missing & pause & exit /b 1 )
if not exist "src\animation" ( echo [ERROR] src\ missing & pause & exit /b 1 )

set "INC=/I. /Iimgui /Isrc /Isrc\imgui /Isrc\imgui\animation /Isrc\animation /Isrc\animation\linear /Isrc\dynamic_size /Ivendor\range-v3\include"
rem These four must match AVETRA's project defines: the fork's sources assume
rem the ImVec2 operators exist, 32-bit wchar glyphs, and no windows.h min/max.
set "DEFS=/D_CRT_SECURE_NO_WARNINGS /DIMGUI_DEFINE_MATH_OPERATORS /D_USE_MATH_DEFINES /DIMGUI_USE_WCHAR32 /DNOMINMAX"
set "CXXFLAGS=/nologo /O2 /Zi /FS /GS /W3 /MT /EHsc /utf-8 /std:c++20 %DEFS% %INC%"
set "OBJ=obj"
if not exist "%OBJ%" mkdir "%OBJ%"

set "FAILED="

echo [1/4] imgui core
for %%F in (imgui imgui_draw imgui_tables imgui_widgets) do (
    cl %CXXFLAGS% /c imgui\%%F.cpp /Fo:%OBJ%\%%F.obj || set "FAILED=1"
)
if defined FAILED goto fail

echo [2/4] backends
cl %CXXFLAGS% /c imgui\backends\imgui_impl_dx11.cpp  /Fo:%OBJ%\impl_dx11.obj  || goto fail
cl %CXXFLAGS% /c imgui\backends\imgui_impl_win32.cpp /Fo:%OBJ%\impl_win32.obj || goto fail

echo [3/4] fork support
set "N=0"
for /r "src" %%F in (*.cpp) do (
    set /a N+=1
    cl %CXXFLAGS% /c "%%F" /Fo:%OBJ%\src_!N!.obj || set "FAILED=1"
)
if defined FAILED goto fail

echo [4/4] loader shell and link
cl %CXXFLAGS% /c lui_theme.cpp /Fo:%OBJ%\lui_theme.obj || goto fail
cl %CXXFLAGS% /c lui_auth.cpp  /Fo:%OBJ%\lui_auth.obj  || goto fail
cl %CXXFLAGS% /c lui_main.cpp  /Fo:%OBJ%\lui_main.obj  || goto fail

link /nologo /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA ^
  /DEBUG:FULL /PDB:SupplyLoaderUI.pdb /OUT:SupplyLoaderUI.exe ^
  %OBJ%\*.obj ^
  kernel32.lib user32.lib gdi32.lib shell32.lib advapi32.lib dwmapi.lib ^
  d3d11.lib dxgi.lib d3dcompiler.lib || goto fail

echo.
echo BUILD_OK  -^>  SupplyLoaderUI.exe
exit /b 0

:fail
echo BUILD_FAIL
exit /b 1
