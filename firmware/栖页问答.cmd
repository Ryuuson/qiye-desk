@echo off
cd /d "%~dp0"
python qiye_agent.py
if errorlevel 1 pause
