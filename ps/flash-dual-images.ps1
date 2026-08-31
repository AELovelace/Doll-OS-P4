[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Port,
    [ValidateSet(0, 180)][int]$ScreenRotation = 180,
    [ValidateSet('prev3', 'postv3')][string]$ChipVariant = 'prev3',
    [ValidateSet(0, 1)][int]$GbaAsyncAudio = 1,
    [switch]$AcknowledgeLittleFsReset
)

$ErrorActionPreference = 'Stop'
if (!$AcknowledgeLittleFsReset) {
    throw 'The dual-image partition table relocates LittleFS and resets internal settings/apps. Back them up, then pass -AcknowledgeLittleFsReset.'
}
$repoRoot = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot 'build.ps1') -ScreenRotation $ScreenRotation -ChipVariant $ChipVariant
& (Join-Path $PSScriptRoot 'build-gba.ps1') -ScreenRotation $ScreenRotation `
    -ChipVariant $ChipVariant -AsyncAudio $GbaAsyncAudio

$arduinoCliCommand = Get-Command arduino-cli -ErrorAction SilentlyContinue
$bundledArduinoCli = Join-Path $env:LOCALAPPDATA 'Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe'
$arduinoCli = if ($arduinoCliCommand) { $arduinoCliCommand.Source } else { $bundledArduinoCli }
$fqbn = "esp32:esp32:esp32p4:ChipVariant=$ChipVariant,FlashSize=16M,PartitionScheme=custom,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc"
$osSketch = Join-Path $repoRoot 'firmware\DollOS_P4'
$osBuild = Join-Path $repoRoot '.build'
& $arduinoCli upload --fqbn $fqbn --port $Port --input-dir $osBuild $osSketch
if ($LASTEXITCODE -ne 0) { throw 'Doll-OS upload failed.' }

& (Join-Path $PSScriptRoot 'flash-gba-image.ps1') -Port $Port `
    -ScreenRotation $ScreenRotation -ChipVariant $ChipVariant `
    -AsyncAudio $GbaAsyncAudio -AcknowledgeExistingDualImageLayout -SkipBuild
