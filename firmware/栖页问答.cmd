@echo off
setlocal
cd /d "%~dp0"
if exist "..\.venv\Scripts\python.exe" set "PATH=%CD%\..\.venv\Scripts;%PATH%"
python qiye_agent.py
if errorlevel 1 pause
