@echo off
setlocal enabledelayedexpansion
chcp 65001 >nul
title 栖页 · 资源管理中心

rem 从脚本自身目录定位仓库根目录：modules\resource_center\ 往上两级
set "MODULE_DIR=%~dp0"
pushd "%MODULE_DIR%..\.." 2>nul
if errorlevel 1 (
  echo [错误] 找不到仓库根目录，请把 start.bat 留在 modules\resource_center\ 里。
  pause
  exit /b 1
)
echo 仓库根目录：%CD%

where python >nul 2>nul
if errorlevel 1 (
  echo [错误] 未找到 python。请安装 Python 3.10+ 并勾选 Add python.exe to PATH，
  echo        或把下文命令里的 python 换成 py -3。
  popd
  pause
  exit /b 1
)

python -c "import flask, PIL, jsonschema" >nul 2>nul
if errorlevel 1 (
  echo [提示] 缺少依赖。请先在仓库根目录运行：
  echo.
  echo   python -m pip install -r modules/contracts/requirements.txt -r modules/resource_center/requirements.txt
  echo.
  echo 安装完成后重新双击本脚本。
  popd
  pause
  exit /b 1
)

echo 启动资源管理中心：http://127.0.0.1:5051/
echo 关闭本窗口或按 Ctrl+C 即可停止。
python -m modules.resource_center.app

popd
endlocal
pause
