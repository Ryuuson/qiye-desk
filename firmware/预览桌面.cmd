@echo off
setlocal
cd /d "%~dp0"
if exist "..\.venv\Scripts\python.exe" set "PATH=%CD%\..\.venv\Scripts;%PATH%"
if "%~1"=="" (
  python sample_desk.py
  if errorlevel 1 goto end
  python desk_pack.py build\sample-desk.zip --preview
) else (
  python desk_pack.py "%~f1" --preview
)
:end
pause
