@echo off
chcp 65001 >nul
python -X utf8 "%~dp0voice_gateway.py" --device
if errorlevel 1 pause
