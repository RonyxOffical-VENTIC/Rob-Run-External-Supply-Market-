@echo off
setlocal

set ROOT=%~dp0
set OUT=%ROOT%build

if not exist "%OUT%" mkdir "%OUT%"

rem A VSPATH inherited from the caller's environment must not decide this,
rem otherwise a failed lookup silently builds with whatever was in scope.
set "VSPATH="
for %%W in (
    "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    "%ProgramFiles%\Microsoft Visual Studio\Installer\vswhere.exe"
) do if not defined VSPATH if exist "%%~W" (
    for /f "usebackq delims=" %%i in (`"%%~W" -latest -products * -property installationPath`) do set "VSPATH=%%i"
)

rem vswhere is not installed on every box; fall back to the fixed layout the
rem other build scripts in this tree use.
for %%P in (
    "C:\Program Files\Microsoft Visual Studio\18\Community"
    "C:\Program Files\Microsoft Visual Studio\18\Professional"
    "C:\Program Files\Microsoft Visual Studio\2022\Community"
    "C:\Program Files\Microsoft Visual Studio\2022\Professional"
) do if not defined VSPATH if exist "%%~P\VC\Auxiliary\Build\vcvars64.bat" set "VSPATH=%%~P"

if not defined VSPATH (
    echo [build] Visual Studio not found.
    exit /b 1
)
if not exist "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" (
    echo [build] vcvars64.bat missing under "%VSPATH%"
    exit /b 1
)

call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1

for %%F in ("%ROOT%payloads\RobRunPort.bin" "%ROOT%payloads\kd2.bin" "%ROOT%payloads\driver.sys" "%ROOT%payloads\WebView2Loader.dll") do (
    if not exist "%%~F" (
        echo [build] payload missing: %%~F
        exit /b 1
    )
)

echo [build] compiling resources...
rc /nologo /fo "%OUT%\supplyware.res" "%ROOT%framework\resources\supplyware.rc"
if errorlevel 1 (
    echo [build] RC FAILED
    exit /b 1
)

set INC=/I"%ROOT%framework" /I"%ROOT%thirdparty\imgui" /I"%ROOT%thirdparty\imgui\backends" /I"%ROOT%thirdparty\freetype\include"

set DEFS=/DIMGUI_ENABLE_FREETYPE /DIMGUI_DEFINE_MATH_OPERATORS /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN

set SRC=^
 "%ROOT%framework\main.cpp" ^
 "%ROOT%framework\gui.cpp" ^
 "%ROOT%framework\backend\loader_backend.cpp" ^
 "%ROOT%framework\elements\button.cpp" ^
 "%ROOT%framework\elements\draw.cpp" ^
 "%ROOT%framework\elements\helpers.cpp" ^
 "%ROOT%framework\elements\textfield.cpp" ^
 "%ROOT%framework\elements\window.cpp" ^
 "%ROOT%framework\elements\products.cpp" ^
 "%ROOT%thirdparty\imgui\imgui.cpp" ^
 "%ROOT%thirdparty\imgui\imgui_draw.cpp" ^
 "%ROOT%thirdparty\imgui\imgui_tables.cpp" ^
 "%ROOT%thirdparty\imgui\imgui_widgets.cpp" ^
 "%ROOT%thirdparty\imgui\imgui_freetype.cpp" ^
 "%ROOT%thirdparty\imgui\backends\imgui_impl_dx11.cpp" ^
 "%ROOT%thirdparty\imgui\backends\imgui_impl_win32.cpp"

set LIBS=d3d11.lib d3dcompiler.lib dxgi.lib dxguid.lib dwmapi.lib windowscodecs.lib ole32.lib user32.lib gdi32.lib shell32.lib crypt32.lib advapi32.lib iphlpapi.lib bcrypt.lib "%ROOT%thirdparty\freetype\win64\freetype.lib"

echo [build] compiling...
cl /nologo /std:c++20 /EHsc /MT /O2 /utf-8 %DEFS% %INC% %SRC% "%OUT%\supplyware.res" /Fo"%OUT%\\" /Fe"%OUT%\SupplyWare.RobRun.exe" /link /SUBSYSTEM:WINDOWS /MACHINE:X64 /OPT:REF /OPT:ICF /DYNAMICBASE /HIGHENTROPYVA %LIBS%

if errorlevel 1 (
    echo [build] FAILED
    exit /b 1
)

if exist "%ROOT%..\1_run" copy /Y "%OUT%\SupplyWare.RobRun.exe" "%ROOT%..\1_run\SupplyWare.RobRun.exe" >nul
if exist "%ROOT%.." copy /Y "%OUT%\SupplyWare.RobRun.exe" "%ROOT%..\SupplyWare.RobRun.exe" >nul
if exist "%ROOT%..\.." copy /Y "%OUT%\SupplyWare.RobRun.exe" "%ROOT%..\..\SupplyWare.RobRun.exe" >nul

echo [build] ok: %OUT%\SupplyWare.RobRun.exe
endlocal
