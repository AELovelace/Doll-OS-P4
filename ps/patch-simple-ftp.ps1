[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

$arduinoCliCommand = Get-Command arduino-cli -ErrorAction SilentlyContinue
$bundledArduinoCli = Join-Path $env:LOCALAPPDATA 'Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe'
if ($arduinoCliCommand) {
    $arduinoCli = $arduinoCliCommand.Source
} elseif (Test-Path -LiteralPath $bundledArduinoCli) {
    $arduinoCli = $bundledArduinoCli
} else {
    throw 'Arduino CLI was not found on PATH or inside Arduino IDE.'
}

$repoRoot = Split-Path -Parent $PSScriptRoot
$repoSketchbook = Split-Path -Parent $repoRoot
$configuredSketchbook = (& $arduinoCli config get directories.user |
    Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
    Select-Object -First 1).Trim()
$documentsSketchbook = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Arduino'
$sketchbookCandidates = @($repoSketchbook, $configuredSketchbook, $documentsSketchbook) |
    Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
    Select-Object -Unique
$ftpLibraryPaths = @($sketchbookCandidates | ForEach-Object {
    $candidate = Join-Path $_ 'libraries\SimpleFTPServer'
    if (Test-Path -LiteralPath (Join-Path $candidate 'FtpServerKey.h')) { $candidate }
})
if ($ftpLibraryPaths.Count -eq 0) {
    throw "SimpleFTPServer was not found in: $($sketchbookCandidates -join ', ')"
}

$ftpStoragePattern = '(?m)^(\s*#define\s+DEFAULT_STORAGE_TYPE_ESP32\s+)\S+'
$storeAvailableOld = 'int16_t na = data.available();'
$storeAvailableNew = 'int na = data.available();'
$storeClampOld = 'na = static_cast<int16_t>(ftp_buf_size);'
$storeClampNew = 'na = static_cast<int>(ftp_buf_size);'

foreach ($ftpLibraryPath in $ftpLibraryPaths) {
    $ftpConfigPath = Join-Path $ftpLibraryPath 'FtpServerKey.h'
    $ftpConfig = Get-Content -LiteralPath $ftpConfigPath -Raw
    if ($ftpConfig -notmatch $ftpStoragePattern) {
        throw "SimpleFTPServer DEFAULT_STORAGE_TYPE_ESP32 setting was not found in $ftpConfigPath"
    }
    $ftpConfigPatched = [regex]::Replace(
        $ftpConfig, $ftpStoragePattern, '${1}STORAGE_SD_MMC', 1)
    if ($ftpConfigPatched -ne $ftpConfig) {
        Set-Content -LiteralPath $ftpConfigPath -Value $ftpConfigPatched -NoNewline
    }

    $ftpSourcePath = Join-Path $ftpLibraryPath 'FtpServer.cpp'
    if (-not (Test-Path -LiteralPath $ftpSourcePath)) {
        throw "SimpleFTPServer source was not found at $ftpSourcePath"
    }
    $ftpSource = Get-Content -LiteralPath $ftpSourcePath -Raw
    $ftpSourceOriginal = $ftpSource
    if ($ftpSource.Contains($storeAvailableOld)) {
        $ftpSource = $ftpSource.Replace($storeAvailableOld, $storeAvailableNew)
    } elseif (-not $ftpSource.Contains($storeAvailableNew)) {
        throw "SimpleFTPServer doStore available-width seam was not found in $ftpSourcePath"
    }
    if ($ftpSource.Contains($storeClampOld)) {
        $ftpSource = $ftpSource.Replace($storeClampOld, $storeClampNew)
    } elseif (-not $ftpSource.Contains($storeClampNew)) {
        throw "SimpleFTPServer doStore buffer-clamp seam was not found in $ftpSourcePath"
    }
    if ($ftpSource -ne $ftpSourceOriginal) {
        Set-Content -LiteralPath $ftpSourcePath -Value $ftpSource -NoNewline
    }

    Write-Host "Configured SimpleFTPServer for SD_MMC and safe STOR lengths: $ftpLibraryPath"
}
