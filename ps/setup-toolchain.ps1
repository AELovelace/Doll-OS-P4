[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop' # Stop immediately when a tool or package installation fails.

$arduinoCliCommand = Get-Command arduino-cli -ErrorAction SilentlyContinue # Prefer an Arduino CLI already available on PATH.
$bundledArduinoCli = Join-Path $env:LOCALAPPDATA 'Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe' # Check Arduino IDE's bundled CLI on Windows.
if ($arduinoCliCommand) { # Use the normal command path when one was discovered.
    $arduinoCli = $arduinoCliCommand.Source # Capture an absolute executable path for every invocation below.
} elseif (Test-Path -LiteralPath $bundledArduinoCli) { # Fall back to the CLI shipped inside Arduino IDE 2.x.
    $arduinoCli = $bundledArduinoCli # Let handlers build without manually changing PATH.
} else {
    throw 'Arduino CLI was not found on PATH or inside Arduino IDE. Install Arduino IDE/CLI and run this script again.' # Give a direct recovery step.
}

& $arduinoCli config init 2>$null # Ensure a CLI configuration exists; an existing config is left intact.
& $arduinoCli core update-index # Refresh the official Arduino and configured vendor package indexes.
& $arduinoCli core install 'esp32:esp32@3.3.10' # Pin the ESP32-P4-capable Arduino core used by this port.

# LovyanGFX is the only display dependency. It carries native ESP32-P4 support for every part
# of this board (Bus_DSI, Panel_EK79007, Touch_GT911) and is the same API the existing Doll-OS
# terminal already draws with, so the port and the code being ported speak one graphics library.
& $arduinoCli lib install 'LovyanGFX@1.2.25' # Pin the version whose P4 MIPI-DSI support this port was written against.
& $arduinoCli lib install 'ArduinoJson@7.4.3' # Dapper catalog parsing and .dapp JSON support.
& $arduinoCli lib install 'ESP32Ping@1.6' # Provide the `ping` command and the ICMP half of `ip scan`.
& $arduinoCli lib install 'esp32ARP@0.1.3' # Provide `ip arp` using the same library and API as DS.
& $arduinoCli lib install 'LibSSH-ESP32@5.8.0' # Provide the outbound `ssh` client used by DS.
& $arduinoCli lib install 'PubSubClient@2.8' # Provide Motoko's MQTT transport.
& $arduinoCli lib install 'SimpleFTPServer@3.0.2' # Provide the cooperative SD-card FTP server.
& $arduinoCli lib install 'ESP32-audioI2S-master@3.4.4' # Decode radio streams and local music into the P4 I2S amplifiers.

#SimpleFTPServer defaults to FFat on ESP32. This board serves the already-mounted SDMMC
#volume, and the library is compiled separately from the sketch, so select that backend
#in every sketchbook copy Arduino might compile. Redirected Documents folders can make
#the IDE's active sketchbook differ from arduino-cli's configured user directory.
$repoRoot = Split-Path -Parent $PSScriptRoot # Find the repository without depending on the caller's working directory.
$repoSketchbook = Split-Path -Parent $repoRoot # Include the sketchbook that physically contains this repository.
$configuredSketchbook = (& $arduinoCli config get directories.user).Trim() # Include arduino-cli's configured/default sketchbook.
$documentsSketchbook = Join-Path ([Environment]::GetFolderPath('MyDocuments')) 'Arduino' # Include Arduino IDE's normal sketchbook location.
$sketchbookCandidates = @($repoSketchbook, $configuredSketchbook, $documentsSketchbook) |
    Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
    Select-Object -Unique # Avoid patching the same resolved sketchbook more than once.
$ftpConfigPaths = @($sketchbookCandidates | ForEach-Object {
    $candidate = Join-Path $_ 'libraries\SimpleFTPServer\FtpServerKey.h' # Resolve the installed library configuration in this sketchbook.
    if (Test-Path -LiteralPath $candidate) { $candidate } # Keep only library copies that actually exist.
})
if ($ftpConfigPaths.Count -eq 0) {
    throw "SimpleFTPServer configuration was not found in: $($sketchbookCandidates -join ', ')"
}
$ftpStoragePattern = '(?m)^(\s*#define\s+DEFAULT_STORAGE_TYPE_ESP32\s+)\S+'
foreach ($ftpConfigPath in $ftpConfigPaths) {
    $ftpConfig = Get-Content -LiteralPath $ftpConfigPath -Raw # Read this installed copy before applying the narrow setting change.
    if ($ftpConfig -notmatch $ftpStoragePattern) {
        throw "SimpleFTPServer DEFAULT_STORAGE_TYPE_ESP32 setting was not found in $ftpConfigPath; refusing an unverified patch."
    }
    $ftpConfigPatched = [regex]::Replace($ftpConfig, $ftpStoragePattern, '${1}STORAGE_SD_MMC', 1) # Select the mounted SD_MMC facade.
    if ($ftpConfigPatched -ne $ftpConfig) {
        Set-Content -LiteralPath $ftpConfigPath -Value $ftpConfigPatched -NoNewline # Persist the backend selected by FtpServer.cpp.
    }
    Write-Host "Configured SimpleFTPServer for SD_MMC: $ftpConfigPath" # Identify every patched library copy for the handler.
}

Write-Host 'CrowPanel P4 toolchain is ready.' # Tell the handler the pinned dependency setup completed.
