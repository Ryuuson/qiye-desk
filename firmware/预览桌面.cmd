@echo off
setlocal
cd /d "%~dp0"
set "PY=..\.venv\Scripts\python.exe"
if "%~1"=="" (
  "%PY%" sample_desk.py
  if errorlevel 1 goto end
  "%PY%" desk_pack.py build\sample-desk.zip --preview
) else (
  "%PY%" desk_pack.py "%~f1" --preview
)
:end
pause
