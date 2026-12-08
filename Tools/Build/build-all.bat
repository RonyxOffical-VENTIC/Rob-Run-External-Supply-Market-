@echo off
call "%~dp0build-port.bat" && call "%~dp0build-colin.bat" && call "%~dp0build-checker.bat"
