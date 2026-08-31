param(
    [switch]$Check # Verify the generated header without replacing it.
)

$ErrorActionPreference = 'Stop' # Make a missing source or malformed header fail immediately.
$repoRoot = Split-Path -Parent $PSScriptRoot # Resolve every input from the repository root.
$appsRoot = Join-Path $repoRoot 'apps' # Read the canonical CrowPanel package sources.
$headerPath = Join-Path $repoRoot 'firmware\DollOS_P4\BundledApps.h' # Update the firmware bundle.
$docPath = Join-Path $repoRoot 'docs\DAPP.txt' # Bundle the P4 checkout's compact language guide.

$bundles = @(
    @{ Symbol = 'BUNDLED_APP_ADVENTURE'; Source = (Join-Path $appsRoot 'adventure.dapp'); Comment = 'apps/adventure.dapp' },
    @{ Symbol = 'BUNDLED_APP_TETRIS'; Source = (Join-Path $appsRoot 'tetris.dapp'); Comment = 'apps/tetris.dapp' },
    @{ Symbol = 'BUNDLED_APP_SNAKE'; Source = (Join-Path $appsRoot 'snake.dapp'); Comment = 'apps/snake.dapp' },
    @{ Symbol = 'BUNDLED_APP_DAPPCHAT'; Source = (Join-Path $appsRoot 'dappchat.dapp'); Comment = 'apps/dappchat.dapp' },
    @{ Symbol = 'BUNDLED_APP_DAPPSTORE'; Source = (Join-Path $appsRoot 'dappstore.dapp'); Comment = 'apps/dappstore.dapp' },
    @{ Symbol = 'BUNDLED_DOC_DAPP'; Source = $docPath; Comment = 'docs/DAPP.txt' }
) # Keep this list aligned with the assets seeded by BundledApps.ino.

$sections = foreach ($bundle in $bundles) {
    if (-not (Test-Path -LiteralPath $bundle.Source -PathType Leaf)) {
        throw "Missing bundled source: $($bundle.Source)" # Refuse a partial generated header.
    }
    $source = [System.IO.File]::ReadAllText($bundle.Source).Replace("`r`n", "`n").Replace("`r", "`n") # Normalize raw literals for stable builds.
    if ($source.Contains(')DOLLAPP"')) {
        throw "Source contains the DOLLAPP raw-string terminator: $($bundle.Source)" # Protect the generated C++ literal.
    }
    if (-not $source.EndsWith("`n")) { $source += "`n" } # Keep the terminator on its own source line.
    "// Generated from $($bundle.Comment) for firmware-side LittleFS seeding.`n" +
        "static const char $($bundle.Symbol)[] = R`"DOLLAPP($source)DOLLAPP`";"
} # Convert each canonical text file into one C++ raw-string constant.

$generated = "#pragma once`n`n" + ($sections -join "`n`n") + "`n" # Produce the complete deterministic header.
$existing = if (Test-Path -LiteralPath $headerPath) { [System.IO.File]::ReadAllText($headerPath).Replace("`r`n", "`n").Replace("`r", "`n") } else { '' } # Compare normalized text.

if ($Check) {
    if ($existing -cne $generated) { throw 'BundledApps.h is stale; run ps/sync-bundled-apps.ps1.' } # Fail CI-style checks on drift.
    Write-Host 'BundledApps.h is current.' # Report successful verification.
    exit 0
}

[System.IO.File]::WriteAllText($headerPath, $generated, [System.Text.UTF8Encoding]::new($false)) # Write UTF-8 without a BOM for Arduino.
Write-Host 'Updated firmware/DollOS_P4/BundledApps.h.' # Confirm the generated artifact changed.
