@echo off
setlocal
cd /d "%~dp0"
if exist "..\.venv\Scripts\python.exe" set "PATH=%CD%\..\.venv\Scripts;%PATH%"
set "bundle=%~1"
if not defined bundle set "bundle=..\modules\resource_center\out\qiye-resources.zip"
if not exist "%bundle%" (
  echo Export a ZIP from QIYE Resource Center first.
  pause
  exit /b 1
)
python desk_pack.py "%bundle%"
if errorlevel 1 (
  pause
  exit /b 1
)
echo Ready: %CD%\build\TF\qiye\desk.qyp
pause
