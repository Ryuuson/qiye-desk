$ErrorActionPreference = 'Stop'
$dir = Join-Path $PSScriptRoot '.debug-tools'
$cli = Join-Path $dir 'arduino-cli.exe'
if (!(Test-Path -LiteralPath $cli)) {
    $cli = (Get-Command arduino-cli.exe -ErrorAction Stop).Source
}
$env:ARDUINO_DIRECTORIES_DATA = Join-Path $dir 'data'
$env:ARDUINO_DIRECTORIES_DOWNLOADS = Join-Path $dir 'downloads'
$env:ARDUINO_DIRECTORIES_USER = Join-Path $dir 'user'
$url = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'
& $cli core update-index --additional-urls $url
if ($LASTEXITCODE -ne 0) { throw 'ESP32 index download failed' }
& $cli core install esp32:esp32@3.3.10 --additional-urls $url
if ($LASTEXITCODE -ne 0) { throw 'ESP32 core installation failed' }

