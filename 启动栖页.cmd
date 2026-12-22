@echo off
chcp 65001 >nul
cd /d "%~dp0"
set "app=ai-desktop-terminal\build\windows-x64\栖页控制中心\栖页控制中心.exe"
if exist "%app%" (
    start "" "%app%"
    exit /b
)
echo 请按 README.md 构建栖页控制中心。
pause
