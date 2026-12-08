@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"
title ROB RUN - map the kernel driver

rem Copy driver.sys to kernel-mode.sys, reject the known-bad image by hash,
rem then invoke the mapper. Read each failure branch before using this script.
rem The mapped image remains resident until reboot; a later source rebuild
rem does not replace a driver already mapped in the current Windows session.

set "BADHASH=EC3A09682C300747DC3029C4BACA5728B01403B20E2193A802BF80DBB14166AA"

echo.
echo ============================================================
echo   ROB RUN - map the kernel driver
echo ============================================================

if not exist "kd2.exe" (
    echo [ERROR] kd2.exe not found in "%CD%"
    pause
    exit /b 1
)
if not exist "driver.sys" (
    echo [ERROR] driver.sys not found in "%CD%"
    pause
    exit /b 1
)

rem ---- use the driver.sys image in this folder ----
copy /Y "driver.sys" "kernel-mode.sys" >nul
if errorlevel 1 (
    echo [STOP] Could not update kernel-mode.sys.
    pause
    exit /b 1
)

rem Reject the exact image identified in the 2026-11-07 crash dump.
for /f %%H in ('powershell -NoProfile -Command "(Get-FileHash -Algorithm SHA256 -LiteralPath 'kernel-mode.sys').Hash"') do set "HASH=%%H"
if not defined HASH (
    echo [STOP] Could not verify the driver image hash.
    pause
    exit /b 1
)
if /I "!HASH!"=="%BADHASH%" (
    echo [STOP] This is the driver image associated with the 0x50 crash.
    echo        Rebuild and deploy the corrected driver before mapping.
    pause
    exit /b 1
)
for %%A in (kernel-mode.sys) do (
    echo.
    echo image : kernel-mode.sys
    echo size  : %%~zA bytes
    echo built : %%~tA
)
echo SHA256: !HASH!
echo.

rem ---- check and configure system security settings (HVCI, VBS, Hypervisor) ----
echo Checking system security configuration...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$need = $false; $checks = @(@('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity','Enabled',0), @('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\KernelShadowStacks','Enabled',0), @('HKLM:\SYSTEM\CurrentControlSet\Control\CI\Config','VulnerableDriverBlocklistEnable',0), @('HKLM:\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard','EnableVulnerableDriverBlocklist',0), @('HKLM:\SYSTEM\CurrentControlSet\Control\Lsa','RunAsPPL',0), @('HKLM:\SYSTEM\CurrentControlSet\Control\Lsa','RunAsPPLBoot',0), @('HKLM:\SOFTWARE\Policies\Microsoft\Windows\System','RunAsPPL',0), @('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\SystemGuard','Enabled',0), @('HKLM:\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard','ConfigureSystemGuardLaunch',2), @('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard','LsaCfgFlags',0), @('HKLM:\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard','LsaCfgFlags',0), @('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard','EnableVirtualizationBasedSecurity',0), @('HKLM:\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard','EnableVirtualizationBasedSecurity',0), @('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard','HyperVVirtualizationBasedSecurityOptout',1)); foreach($c in $checks){ $p = (Get-ItemProperty -Path $c[0] -Name $c[1] -ErrorAction SilentlyContinue).$($c[1]); if($null -eq $p -or [int]$p -ne [int]$c[2]){ $need = $true; break; } }; if(-not $need){ try { $b = bcdedit.exe 2>&1 | Out-String; if($b -notmatch 'hypervisorlaunchtype\s+off'){ $need = $true } } catch { $need = $true } }; if($need){ exit 101 } else { exit 0 }"

if errorlevel 101 (
    echo [SYSTEM] Configuring system security settings (HVCI, VBS, Hypervisor)...
    powershell -NoProfile -ExecutionPolicy Bypass -Command ^
      "Start-Process powershell -ArgumentList '-NoProfile -ExecutionPolicy Bypass -Command \"reg add ''HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity'' /v ''Enabled'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\KernelShadowStacks'' /v ''Enabled'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\CI\Config'' /v ''VulnerableDriverBlocklistEnable'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard'' /v ''EnableVulnerableDriverBlocklist'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\Lsa'' /v ''RunAsPPL'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\Lsa'' /v ''RunAsPPLBoot'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SOFTWARE\Policies\Microsoft\Windows\System'' /v ''RunAsPPL'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\SystemGuard'' /v ''Enabled'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard'' /v ''ConfigureSystemGuardLaunch'' /t REG_DWORD /d 2 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard'' /v ''LsaCfgFlags'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard'' /v ''LsaCfgFlags'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard'' /v ''EnableVirtualizationBasedSecurity'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard'' /v ''EnableVirtualizationBasedSecurity'' /t REG_DWORD /d 0 /f; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard'' /v ''HyperVVirtualizationBasedSecurityOptout'' /t REG_DWORD /d 1 /f; bcdedit /set hypervisorlaunchtype off; bcdedit /set vsmlaunchtype off; reg add ''HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard'' /v ''HypervisorLaunchTypeConfigured'' /t REG_DWORD /d 1 /f; Set-ItemProperty -Path ''HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy'' -Name ''VerifiedAndReputablePolicyState'' -Type DWord -Value 0; try { Set-MpPreference -EnableVulnerableDriverBlocklist $false } catch {}; '''' \"' -Verb RunAs -Wait"
    echo.
    echo ============================================================
    echo   [SYSTEM] System configured.
    echo   Please restart your PC and load again.
    echo ============================================================
    echo.
    pause
    exit /b 0
)

echo [SYSTEM] Registry settings verified. Checking live VBS / HVCI state...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$v = Get-CimInstance -Namespace root\microsoft\windows\deviceguard -ClassName Win32_DeviceGuard -ErrorAction SilentlyContinue; $r = @($v.SecurityServicesRunning); if($r -contains 2){ exit 101 } else { exit 0 }"
if errorlevel 101 (
    echo.
    echo ============================================================
    echo   [SYSTEM] HVCI security service is still running in this session.
    echo   The registry settings are already off; Windows needs a restart.
    echo ============================================================
    echo.
    choice /C YN /N /T 30 /D N /M "Restart Windows now? [Y/N] "
    if errorlevel 2 (
        echo Please restart manually, then run MAP-DRIVER.bat once again.
    ) else (
        shutdown.exe /r /t 5
    )
    exit /b 0
)

rem ---- configure CI policy (disable vulnerable driver blocklist) ----
echo Configuring CI policy (disabling driver blocklist)...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "try { Start-Process powershell -ArgumentList '-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \"Set-ItemProperty -Path ''HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy'' -Name ''VerifiedAndReputablePolicyState'' -Type DWord -Value 0; '''' \"' -Verb RunAs -Wait } catch {}"

rem ---- map ---------------------------------------------------------
echo Mapping (elevation prompt follows)...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "try { $p = Start-Process -FilePath '.\kd2.exe' -ArgumentList '.\kernel-mode.sys' -WorkingDirectory (Get-Location) -Verb RunAs -PassThru -Wait; exit $p.ExitCode } catch { exit 9 }"
set "RC=%ERRORLEVEL%"
echo kd2.exe exit code: %RC%

rem ---- report ------------------------------------------------------
echo.
echo kd2.exe returned %RC%. Exit code 0 means the image was mapped.
echo If it did not map: reboot, then run this script ONCE. Also check
echo that Memory Integrity / Core Isolation is turned off - the mapper
echo cannot load an image while HVCI is active.
echo.
echo ------------------------------------------------------------
echo  Overlay :  START.bat       (hidden - End in game, or close the game)
echo  Alt     :  START-MASQ.bat  (appears in Task Manager as dllhost.exe)
echo ------------------------------------------------------------
echo.
pause
endlocal





