[CmdletBinding()]
param(
    [string]$Port = '',                              # Accept an explicit serial port only when the handler intends to upload.
    [switch]$Upload,                                 # Keep compiling and flashing as separate, intentional actions.
    [ValidateSet(0, 180)][int]$ScreenRotation = 180 # Keep both supported orientations in the 1024x600 landscape layout.
)

$ErrorActionPreference = 'Stop' # Stop on the first failed command instead of uploading stale artifacts.
$repoRoot = Split-Path -Parent $PSScriptRoot # Resolve paths relative to this repository, not the caller's directory.
$sketchPath = Join-Path $repoRoot 'firmware\DollOS_P4' # Point Arduino CLI at the self-contained P4 sketch.
$buildPath = Join-Path $repoRoot '.build' # Keep generated artifacts outside tracked source directories.
$fqbn = 'esp32:esp32:esp32p4:FlashSize=16M,PartitionScheme=custom,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc' # Match CrowPanel flash/PSRAM and keep USB debug serial available.
$screenRotationFlag = "compiler.cpp.extra_flags=-DDOLL_SCREEN_ROTATION=$ScreenRotation" # Pass the requested degree value into the panel startup code.
# PartitionScheme=custom selects firmware\DollOS_P4\partitions.csv. The stock schemes are
# wrong here: the 16MB ones with a data partition give it subtype `fat`, and LittleFS looks
# for one labelled `spiffs`. See that file's header. Note it also disables the IDE's overrun
# warning -- the app slot is 6,553,600 bytes, whatever the reported percentage claims.

& (Join-Path $PSScriptRoot 'sync-bundled-apps.ps1') -Check # Refuse to compile stale firmware-owned DAPP sources.

$arduinoCliCommand = Get-Command arduino-cli -ErrorAction SilentlyContinue # Prefer an Arduino CLI already available on PATH.
$bundledArduinoCli = Join-Path $env:LOCALAPPDATA 'Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe' # Check Arduino IDE's bundled CLI on Windows.
if ($arduinoCliCommand) { # Use the normal command path when one was discovered.
    $arduinoCli = $arduinoCliCommand.Source # Capture an absolute executable path for compiling and uploading.
} elseif (Test-Path -LiteralPath $bundledArduinoCli) { # Fall back to the CLI shipped inside Arduino IDE 2.x.
    $arduinoCli = $bundledArduinoCli # Avoid requiring handlers to edit PATH manually.
} else {
    throw 'Arduino CLI was not found on PATH or inside Arduino IDE. Run ps\setup-toolchain.ps1 after installing it.' # Explain recovery.
}


& $arduinoCli compile --warnings all --fqbn $fqbn --build-property $screenRotationFlag --output-dir $buildPath $sketchPath # Build the chosen panel orientation and surface porting warnings.
& (Join-Path $PSScriptRoot 'patch-simple-ftp.ps1') # Keep the external FTP library reproducibly patched before every build.
& $arduinoCli compile --warnings all --fqbn $fqbn --output-dir $buildPath $sketchPath # Build a fresh P4 image and surface porting warnings.
if ($LASTEXITCODE -ne 0) { # Translate native-tool failure into a terminating PowerShell error.
    throw "CrowPanel build failed with exit code $LASTEXITCODE." # Prevent an upload after a failed compilation.
}

if ($Upload) { # Upload only when the handler explicitly supplied the switch.
    if ([string]::IsNullOrWhiteSpace($Port)) { # Require a concrete target when multiple ESP boards may be attached.
        throw 'Pass -Port COMx together with -Upload; automatic port selection is intentionally disabled.' # Avoid flashing DS-Slave.
    }
    & $arduinoCli upload --fqbn $fqbn --port $Port --input-dir $buildPath $sketchPath # Flash the already-built artifact to the named CrowPanel.
    if ($LASTEXITCODE -ne 0) { # Surface upload failures as script failures.
        throw "CrowPanel upload failed with exit code $LASTEXITCODE." # Preserve a clear error for the handler.
    }
}
