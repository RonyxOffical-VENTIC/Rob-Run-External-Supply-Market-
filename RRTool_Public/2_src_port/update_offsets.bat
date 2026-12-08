@echo off
setlocal
cd /d "%~dp0"
set "DOTNET_ROLL_FORWARD=LatestMajor"
set "GAME_DLL=C:\Program Files (x86)\Steam\steamapps\common\ROB RUN\GameAssembly.dll"
set "META_DAT=C:\Program Files (x86)\Steam\steamapps\common\ROB RUN\ROB RUN_Data\il2cpp_data\Metadata\global-metadata.dat"
set "DUMP_OUT=%~dp0..\..\dumps\robrun_live_latest"
rem DUMPER must point at your own Il2CppDumper-v39 checkout; it is not in this repo.
set "DUMPER=C:\Tools\Il2CppDumper-v39\Il2CppDumper-39\Il2CppDumper\Il2CppDumper.csproj"
if not exist "%DUMPER%" ( echo [ERROR] DUMPER not found: "%DUMPER%" & exit /b 1 )

if not exist "%DUMP_OUT%" mkdir "%DUMP_OUT%"
echo [1/4] Dumping ROB RUN...
dotnet run --project "%DUMPER%" -c Release --framework net8.0 -- "%GAME_DLL%" "%META_DAT%" "%DUMP_OUT%" || goto fail

echo [2/4] Updating SDK offsets...
node "%~dp0update_sdk_offsets.js" "%DUMP_OUT%\dump.cs" || goto fail

if not exist "%DUMP_OUT%\SDK" mkdir "%DUMP_OUT%\SDK"
copy /Y robrun_sdk_offsets.h "%DUMP_OUT%\SDK\" >nul
copy /Y robrun_offsets.h "%DUMP_OUT%\SDK\" >nul

echo [3/4] Rebuilding all binaries...
call build_port.bat || goto fail
call build_colin.bat || goto fail

echo [4/4] AUTO_UPDATE_OK
exit /b 0

:fail
echo AUTO_UPDATE_FAIL
exit /b 1
