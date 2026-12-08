@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
dumpbin /disasm "C:\program files (x86)\steam\steamapps\common\Rob Run\ROB RUN_Data\Plugins\x86_64\EOSSDK-Win64-Shipping.dll" > "c:\Users\TaySt\Downloads\RRTool\disasm_full.txt"
echo DONE
