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
& $arduinoCli lib install 'ESP32_Display_Panel@1.0.4' # Install the panel abstraction matching Elecrow V1.1.
& $arduinoCli lib install 'lvgl@8.3.11' # Install the LVGL major version used by Elecrow's V1.1 port layer.
& $arduinoCli lib install 'ESP32_IO_Expander@1.1.1' # Install the exact IO-expander dependency bundled by Elecrow V1.1.
& $arduinoCli lib install 'esp-lib-utils@0.2.3' # Install the exact utility dependency bundled by Elecrow V1.1.

Write-Host 'CrowPanel P4 toolchain is ready.' # Tell the handler the pinned dependency setup completed.
