@echo off
setlocal
cd /d "%~dp0"
if exist "..\.venv\Scripts\pythonw.exe" set "PATH=%CD%\..\.venv\Scripts;%PATH%"
pythonw.exe voice_agent.py --stop
