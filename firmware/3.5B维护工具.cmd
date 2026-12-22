@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"
if exist "..\.venv\Scripts\pythonw.exe" set "PATH=%CD%\..\.venv\Scripts;%PATH%"
start "" pythonw.exe "control_center.py"
