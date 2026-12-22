param([switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$buildRoot = $PSScriptRoot
$temporaryDrive = $null
$previousData = $env:ARDUINO_DIRECTORIES_DATA
$previousDownloads = $env:ARDUINO_DIRECTORIES_DOWNLOADS
$previousUser = $env:ARDUINO_DIRECTORIES_USER

try {
    # The ESP32 linker cannot reliably read library paths containing Chinese characters.
    if ($buildRoot -match '[^\x00-\x7F]') {
        $usedDrives = [System.IO.Directory]::GetLogicalDrives()
        $availableDrive = @('Z:', 'Y:', 'X:', 'W:', 'V:', 'U:', 'T:', 'S:', 'R:', 'Q:') |
            Where-Object { "$($_)\" -notin $usedDrives } | Select-Object -First 1
        if (-not $availableDrive) {
            throw 'No free drive letter is available for the compiler path mapping.'
        }
        & subst.exe $availableDrive $PSScriptRoot
        if ($LASTEXITCODE -ne 0) {
            throw 'Could not create the temporary compiler path mapping.'
        }
        $temporaryDrive = $availableDrive
        $buildRoot = "$temporaryDrive\"
    }

    $toolsDirectory = Join-Path $buildRoot '.debug-tools'
    $env:ARDUINO_DIRECTORIES_DATA = Join-Path $toolsDirectory 'data'
    $env:ARDUINO_DIRECTORIES_DOWNLOADS = Join-Path $toolsDirectory 'downloads'
    $env:ARDUINO_DIRECTORIES_USER = Join-Path $toolsDirectory 'user'
    $board = 'esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,FlashMode=dio,PartitionScheme=app3M_fat9M_16MB,USBMode=hwcdc,CDCOnBoot=cdc'
    $project = Join-Path $buildRoot 'QiyeHome'
    $output = Join-Path $buildRoot 'build'
    $cache = Join-Path $toolsDirectory 'build-cache'

    $sensorLib = Join-Path (Split-Path $PSScriptRoot) 'ESP32-S3-Touch-LCD-3.5B-Demo\Arduino\libraries\SensorLib'
    $cli = Join-Path $toolsDirectory 'arduino-cli.exe'
    if (!(Test-Path -LiteralPath $cli)) {
        $cli = (Get-Command arduino-cli.exe -ErrorAction Stop).Source
    }
    $exportArgs = @()
    if (!$CheckOnly) { $exportArgs = @('--output-dir', $output) }
    & $cli compile --library $sensorLib --fqbn $board --build-property build.flash_freq=40m --build-path $cache @exportArgs $project
    if ($LASTEXITCODE -ne 0) {
        throw "Compilation failed with exit code $LASTEXITCODE"
    }
    if ($CheckOnly) {
        Write-Host 'Compile check complete. No firmware exported.'
    } else {
        Write-Host "Firmware output: $(Join-Path $PSScriptRoot 'build')"
    }
}
finally {
    $env:ARDUINO_DIRECTORIES_DATA = $previousData
    $env:ARDUINO_DIRECTORIES_DOWNLOADS = $previousDownloads
    $env:ARDUINO_DIRECTORIES_USER = $previousUser
    if ($temporaryDrive) {
        & subst.exe $temporaryDrive /d
    }
}
