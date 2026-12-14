@echo off
cd /d "%~dp0"
python pc_companion.py monitor
if errorlevel 1 pause
