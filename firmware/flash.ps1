$ErrorActionPreference = 'Stop'

$image = 'build/QiyeHome.ino.bin'
$esptool = '.debug-tools/data/packages/esp32/tools/esptool_py/5.3.0/esptool.exe'
$expectedMac = 'b8:1f:3f:d6:33:3c'

Push-Location -LiteralPath $PSScriptRoot
try {
    if (!(Test-Path -LiteralPath $image -PathType Leaf)) {
        throw '找不到已编译的固件。先运行 firmware/build.ps1。'
    }
    $ports = @(Get-CimInstance Win32_PnPEntity -Filter "PNPClass='Ports'" |
        Where-Object { $_.Status -eq 'OK' -and $_.DeviceID -like 'USB\VID_303A&PID_1001*' } |
        ForEach-Object { if ($_.Name -match '\((COM\d+)\)') { $Matches[1] } })
    if ($ports.Count -eq 0) { throw '电脑没有识别到栖页。用 USB 数据线连接主板，再双击烧录。' }
    if ($ports.Count -gt 1) { throw '发现多块 ESP32 主板。请只保留栖页主板，再双击烧录。' }
    $port = $ports[0]
    Write-Host "正在确认 $port 上的栖页主板…"
    $probe = & $esptool --chip esp32s3 --port $port --after no-reset read-mac
    if ($LASTEXITCODE -ne 0) { throw "读取主板失败。请关闭占用 $port 的串口监视器后重试。" }
    $mac = [regex]::Match(($probe -join "`n"), '(?mi)^MAC:\s*([0-9a-f:]{17})').Groups[1].Value
    if ($mac -ne $expectedMac) {
        & $esptool --chip esp32s3 --port $port --before no-reset run | Out-Null
        throw "当前 $port 连接的是另一块主板。"
    }
    & $esptool --chip esp32s3 --port $port --baud 460800 --before no-reset write-flash 0x10000 $image
    if ($LASTEXITCODE -ne 0) { throw '烧录未完成。检查 USB 连接后重新运行脚本。' }
    Write-Host '烧录完成，已校验写入并重启。'
} catch {
    Write-Host $_.Exception.Message -ForegroundColor Red
    exit 1
} finally {
    Pop-Location
}
