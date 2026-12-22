@echo off
chcp 65001 >nul
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0flash.ps1"
set "flash_result=%errorlevel%"
pause
exit /b %flash_result%
