[CmdletBinding()]
param(
    [ValidateSet(0, 180)][int]$ScreenRotation = 180,
    [ValidateSet('prev3', 'postv3')][string]$ChipVariant = 'prev3',
    [ValidateSet(0, 1)][int]$AsyncAudio = 1
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$sketchPath = Join-Path $repoRoot 'firmware\DollOS_P4_GBA'
$buildPath = Join-Path $repoRoot '.build-gba'
$fqbn = "esp32:esp32:esp32p4:ChipVariant=$ChipVariant,FlashSize=16M,PartitionScheme=custom,PSRAM=enabled,USBMode=hwcdc,CDCOnBoot=cdc"

$arduinoCliCommand = Get-Command arduino-cli -ErrorAction SilentlyContinue
$bundledArduinoCli = Join-Path $env:LOCALAPPDATA 'Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe'
if ($arduinoCliCommand) {
    $arduinoCli = $arduinoCliCommand.Source
} elseif (Test-Path -LiteralPath $bundledArduinoCli) {
    $arduinoCli = $bundledArduinoCli
} else {
    throw 'Arduino CLI was not found on PATH or inside Arduino IDE.'
}

$defines = @(
    "-DDOLL_SCREEN_ROTATION=$ScreenRotation",
    '-DDOLL_EMULATOR_IMAGE=1',
    '-DRETRO_GO=1',
    '-DROM_BUFFER_SIZE=16',
    '-DGBA_SOUND_FREQUENCY=32768',
    '-DOVERCLOCK_60FPS=1',
    '-DGBA_SWI_HLE=0',
    '-DGBA_P4_THUMB_DYNAREC=0',
    '-DGBA_P4_ASYNC_PREDECODE=0',
    '-DGBA_RUNTIME_HOT_STATS=0',
    '-DGBA_SOUND_DIAGNOSTICS=0',
    '-DGBA_RFU_ENABLED=0',
    '-DDOLL_GBA_VERBOSE_DIAGNOSTICS=0',
    "-DDOLL_GBA_ASYNC_AUDIO=$AsyncAudio"
) -join ' '
$cppFlags = "compiler.cpp.extra_flags=$defines"
$cFlags = "compiler.c.extra_flags=$defines"
$optimization = 'compiler.optimization_flags=-O3 -fomit-frame-pointer -ffast-math'

& $arduinoCli compile --warnings all --fqbn $fqbn `
    --build-property $cppFlags --build-property $cFlags `
    --build-property $optimization --output-dir $buildPath $sketchPath
if ($LASTEXITCODE -ne 0) {
    throw "CrowPanel GBA build failed with exit code $LASTEXITCODE."
}

$image = Join-Path $buildPath 'DollOS_P4_GBA.ino.bin'
if (!(Test-Path -LiteralPath $image)) {
    throw "GBA application image was not produced at $image."
}
$bytes = (Get-Item -LiteralPath $image).Length
if ($bytes -gt 0x300000) {
    throw "GBA image is $bytes bytes and exceeds the 3 MiB emulator partition."
}
Write-Host ("GBA image: {0} bytes of 3145728 ({1:N1}%)" -f $bytes, ($bytes * 100.0 / 0x300000))
