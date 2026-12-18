<#
.SYNOPSIS
Build a Máy ảo VQEAF (ABI v6) variant of VQEAF Store from the same sources.

.DESCRIPTION
The main project is ABI v9 (host-brokered network). The bundled qeaf-sim.exe in
the IDE only implements ABI v6, so "Run Máy ảo VQEAF" rejects the v9 package.
This script stages the project under build\vm-project with an ABI v6 manifest
(same src/ and assets/, no net.internet permission) and builds the x86_64
package for the simulator:

    build\vm\vqeaf-store-vm-x86_64.qeapp

The embedded Airtable catalog still works; the "Lam moi" button reports that
live refresh needs ABI v9. The main manifest.json is never modified.
#>
[CmdletBinding()]
param(
    [string]$Sdk = "",
    [switch]$Run
)

$ErrorActionPreference = "Stop"
$project = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))

function Find-Sdk {
    if ($Sdk -ne "") { return $Sdk }
    if ($env:VQEAF_SDK) { return $env:VQEAF_SDK }
    for ($dir = $project; $dir; $dir = Split-Path $dir -Parent) {
        $candidate = Join-Path $dir "sdk\cli\qeaf.py"
        if (Test-Path $candidate) { return $candidate }
    }
    throw "SDK not found: pass -Sdk PATH\sdk\cli\qeaf.py or set VQEAF_SDK"
}

$sdk = Find-Sdk
if (-not (Test-Path $sdk)) { throw "SDK CLI not found: $sdk" }

$stage = Join-Path $project "build\vm-project"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force (Join-Path $stage "src") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $stage "assets") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $stage "packaging") | Out-Null

Copy-Item (Join-Path $project "src\*") (Join-Path $stage "src") -Recurse
Copy-Item (Join-Path $project "assets\icon.png"), (Join-Path $project "assets\icon.rgba") `
    (Join-Path $stage "assets")

# ABI v6 manifest: same identity, no network permission.
$manifest = Get-Content (Join-Path $project "manifest.json") -Raw | ConvertFrom-Json
$manifest.abi_version = 6
$manifest.id = "org.vqeaf.store.vm"
$manifest.description = "VQEAF Store for the ABI v6 simulator (embedded catalog only)"
$manifest.min_os = "0.2.0"
$manifest.permissions = @("ui.display", "input.receive")
$vmManifest = $manifest | ConvertTo-Json -Depth 8
[System.IO.File]::WriteAllText((Join-Path $stage "manifest.json"), $vmManifest + "`n")

@'
{
  "format": "qeapp-packaging",
  "format_version": 1,
  "name": "vqeaf-store-vm"
}
'@ | Set-Content -Encoding ascii (Join-Path $stage "packaging\package.json")

& python $sdk build $stage --config release --target x86_64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$outDir = Join-Path $project "build\vm"
New-Item -ItemType Directory -Force $outDir | Out-Null
$built = Get-ChildItem (Join-Path $stage "build\releases") -Filter "*.qeapp" | Select-Object -First 1
Copy-Item $built.FullName (Join-Path $outDir "vqeaf-store-vm-x86_64.qeapp") -Force
$vmPackage = Join-Path $outDir "vqeaf-store-vm-x86_64.qeapp"
Write-Output "VM package: $vmPackage"

if ($Run) {
    # Standalone Máy ảo VQEAF window (the IDE embeds the same qeaf-sim.exe).
    $engine = Split-Path (Split-Path (Split-Path $sdk -Parent) -Parent) -Parent
    $sim = Join-Path $engine "build\qeapp-simulator\qeaf-sim.exe"
    if (-not (Test-Path $sim)) { throw "qeaf-sim.exe not found: $sim" }
    Write-Output "running $sim $vmPackage --device violet --ui"
    & $sim $vmPackage --device violet --ui
    exit $LASTEXITCODE
}
