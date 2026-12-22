@echo off
setlocal
cd /d "%~dp0"
if exist "..\.venv\Scripts\pythonw.exe" set "PATH=%CD%\..\.venv\Scripts;%PATH%"
if "%~1"=="" (
  start "" pythonw.exe "%~dp0resource_tool.py"
) else (
  start "" pythonw.exe "%~dp0resource_tool.py" "%~f1"
)
