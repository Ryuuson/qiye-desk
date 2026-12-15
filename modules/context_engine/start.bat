@echo off
setlocal
set "PYTHONUTF8=1"
cd /d "%~dp0..\.."
if /i "%~1"=="live" (
  python -m modules.context_engine.context_engine --live --interval 2
) else if /i "%~1"=="once" (
  python -m modules.context_engine.context_engine --live --once
) else (
  python -m modules.context_engine.context_engine --replay modules/contracts/examples/input.jsonl
)
set "RC=%ERRORLEVEL%"
endlocal & exit /b %RC%
