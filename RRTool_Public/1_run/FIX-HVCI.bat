@echo off
setlocal EnableExtensions
cd /d "%~dp0"
title ROB RUN - disable HVCI / VBS

net session >nul 2>&1
if errorlevel 1 (
  echo Requesting administrator permissions...
  powershell -NoProfile -Command "Start-Process -FilePath '%~f0' -Verb RunAs"
  exit /b
)

echo ============================================================
echo   Disable Core Isolation / VBS for ROB RUN driver mapping
echo ============================================================
echo.

set "DG=HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard"
reg add "%DG%\Scenarios\HypervisorEnforcedCodeIntegrity" /v Enabled /t REG_DWORD /d 0 /f
reg add "%DG%\Scenarios\KernelShadowStacks" /v Enabled /t REG_DWORD /d 0 /f
reg add "%DG%" /v EnableVirtualizationBasedSecurity /t REG_DWORD /d 0 /f
reg add "%DG%" /v HyperVVirtualizationBasedSecurityOptout /t REG_DWORD /d 1 /f
reg add "%DG%" /v LsaCfgFlags /t REG_DWORD /d 0 /f
reg add "HKLM\SYSTEM\CurrentControlSet\Control\CI\Config" /v VulnerableDriverBlocklistEnable /t REG_DWORD /d 0 /f
reg add "HKLM\SYSTEM\CurrentControlSet\Control\CI\Policy" /v VerifiedAndReputablePolicyState /t REG_DWORD /d 0 /f
reg add "HKLM\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard" /v EnableVirtualizationBasedSecurity /t REG_DWORD /d 0 /f
reg add "HKLM\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard" /v EnableVulnerableDriverBlocklist /t REG_DWORD /d 0 /f
reg add "HKLM\SOFTWARE\Policies\Microsoft\Windows\DeviceGuard" /v ConfigureSystemGuardLaunch /t REG_DWORD /d 2 /f
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Lsa" /v RunAsPPL /t REG_DWORD /d 0 /f
reg add "HKLM\SYSTEM\CurrentControlSet\Control\Lsa" /v RunAsPPLBoot /t REG_DWORD /d 0 /f

echo.
echo Applying boot configuration...
set "BCDOK="
bcdedit /set hypervisorlaunchtype off
if not errorlevel 1 set "BCDOK=1"
bcdedit /set vsmlaunchtype off
if defined BCDOK reg add "%DG%" /v HypervisorLaunchTypeConfigured /t REG_DWORD /d 1 /f

echo.
echo Current state (2 = still running until restart):
powershell -NoProfile -Command "$v=Get-CimInstance -Namespace root\microsoft\windows\deviceguard -ClassName Win32_DeviceGuard -ErrorAction SilentlyContinue; if($v){'VBS status: '+$v.VirtualizationBasedSecurityStatus}"
echo.
echo A restart is required before the driver can be mapped.
choice /C YN /N /T 30 /D N /M "Restart Windows now? [Y/N] "
if errorlevel 2 (
  echo Restart manually, then run MAP-DRIVER.bat.
  exit /b 0
)
shutdown.exe /r /t 5
