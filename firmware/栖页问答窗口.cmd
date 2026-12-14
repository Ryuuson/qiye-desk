@echo off
cd /d "%~dp0"
python agent_window.py
if errorlevel 1 pause
