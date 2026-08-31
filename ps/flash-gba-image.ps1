[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Port,
    [ValidateSet(0, 180)][int]$ScreenRotation = 180,
    [ValidateSet('prev3', 'postv3')][string]$ChipVariant = 'prev3',
    [ValidateSet(0, 1)][int]$AsyncAudio = 1,
    [switch]$AcknowledgeExistingDualImageLayout,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
if (!$AcknowledgeExistingDualImageLayout) {
    throw 'This writes 0x650000 directly. Confirm the dual-image partition table is already installed, then pass -AcknowledgeExistingDualImageLayout.'
}

$repoRoot = Split-Path -Parent $PSScriptRoot
if (!$SkipBuild) {
    & (Join-Path $PSScriptRoot 'build-gba.ps1') `
        -ScreenRotation $ScreenRotation -ChipVariant $ChipVariant `
        -AsyncAudio $AsyncAudio
}

$gbaImage = Join-Path $repoRoot '.build-gba\DollOS_P4_GBA.ino.bin'
if (!(Test-Path -LiteralPath $gbaImage)) {
    throw "GBA application image was not found at $gbaImage."
}
$gbaBytes = (Get-Item -LiteralPath $gbaImage).Length
if ($gbaBytes -gt 0x300000) {
    throw "GBA image is $gbaBytes bytes and exceeds the 3 MiB emulator partition."
}
$expectedHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $gbaImage).Hash

$packageRoot = Join-Path $env:LOCALAPPDATA 'Arduino15\packages\esp32'
$esptool = Get-ChildItem -LiteralPath (Join-Path $packageRoot 'tools\esptool_py') `
        -Filter esptool.exe -Recurse |
    Sort-Object FullName -Descending | Select-Object -First 1
if (!$esptool) { throw 'Could not locate the ESP32 Arduino esptool executable.' }

Write-Host "GBA_FLASH_SOURCE offset=0x650000 bytes=$gbaBytes sha256=$expectedHash"
& $esptool.FullName --chip esp32p4 --port $Port --baud 460800 `
    --before default-reset --after hard-reset write-flash -z --flash-mode dio `
    --flash-freq 80m --flash-size 16MB 0x650000 $gbaImage
if ($LASTEXITCODE -ne 0) { throw 'GBA partition upload failed.' }

$readback = Join-Path ([IO.Path]::GetTempPath()) `
    ("doll-gba-readback-{0}.bin" -f [guid]::NewGuid().ToString('N'))
try {
    & $esptool.FullName --chip esp32p4 --port $Port --baud 460800 `
        --before default-reset --after hard-reset read-flash `
        0x650000 $gbaBytes $readback
    if ($LASTEXITCODE -ne 0) { throw 'GBA partition readback failed.' }
    $actualHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $readback).Hash
    if ($actualHash -ne $expectedHash) {
        throw "GBA flash verification failed: expected $expectedHash, read $actualHash."
    }
    Write-Host "GBA_FLASH_VERIFIED offset=0x650000 bytes=$gbaBytes sha256=$actualHash"
} finally {
    if (Test-Path -LiteralPath $readback) {
        Remove-Item -LiteralPath $readback -Force
    }
}
