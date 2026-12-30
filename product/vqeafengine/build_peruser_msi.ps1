param(
    [string]$Stage = '',
    [string]$Harvest = '',
    [string]$WixDir = '',
    [string]$WorkRoot = '',
    [string]$Out = ''
)

$ErrorActionPreference = 'Stop'

# Build a per-user VQEAFEngine MSI from the same stage the per-machine package
# was made from. Identical payload and UpgradeCode; only the install scope
# differs. Reuses the already-harvested stage-files.wxs rather than re-walking
# 17,470 files. Pass -Stage/-Harvest/-WorkRoot to package a fresh release stage.

$Root = 'D:\desktop-webapps\VQEAFEngine'
$Product = Join-Path $Root 'product\vqeafengine'
if (-not $Stage) { $Stage = Join-Path $Root 'tmp\vqeafengine-repack-20261205-071304\stage' }
if (-not $WorkRoot) { $WorkRoot = Join-Path $Root 'tmp\peruser-20261205' }
if (-not $Out) { $Out = Join-Path $Root 'dist-vqeafengine\VQEAFEngine-1.0.0-x64-user.msi' }
$wixWork = Join-Path $WorkRoot 'wix'

$wix3 = if ($WixDir) { $WixDir } else { $env:WIX314_BIN }
if (-not $wix3) {
    foreach ($candidate in @(
        'C:\Program Files (x86)\WiX Toolset v3.14\bin',
        'C:\Program Files\WiX Toolset v3.14\bin',
        (Join-Path $Root 'tmp\wix314\unpacked\tools')
    )) {
        if (Test-Path -LiteralPath (Join-Path $candidate 'candle.exe')) { $wix3 = $candidate; break }
    }
}
if (-not $wix3) { throw 'WiX 3.14 not found. Install it, set $env:WIX314_BIN, or extract the WiX 3.14.1 NuGet package into tmp\wix314\unpacked\tools' }
$heat = Join-Path $wix3 'heat.exe'
$candle = Join-Path $wix3 'candle.exe'
$light = Join-Path $wix3 'light.exe'
foreach ($tool in @($heat, $candle, $light)) {
    if (-not (Test-Path -LiteralPath $tool)) { throw "WiX 3.14 missing: $tool" }
}
if (-not (Test-Path -LiteralPath $Stage)) { throw "Stage missing: $Stage" }

New-Item -ItemType Directory -Path $wixWork -Force | Out-Null

$sourceHarvest = if ($Harvest) { $Harvest } else { Join-Path $Root 'tmp\vqeafengine-repack-20261205-071304\wix\stage-files.wxs' }
$harvest = Join-Path $wixWork 'stage-files.wxs'
if (Test-Path -LiteralPath $sourceHarvest) {
    Copy-Item -LiteralPath $sourceHarvest -Destination $harvest -Force
    Write-Host "[REUSE] $sourceHarvest"
} else {
    & $heat dir $Stage -cg VQEAFEngineFiles -dr INSTALLFOLDER -srd -sreg -gg -ke -var var.StageDir -out $harvest
    if ($LASTEXITCODE -ne 0) { throw 'WiX heat failed' }
}

$defines = @('-nologo', '-arch', 'x64', "-dStageDir=$Stage", "-dProjectRoot=$Root")

& $candle @defines -out (Join-Path $wixWork 'stage-files.wixobj') $harvest
if ($LASTEXITCODE -ne 0) { throw 'candle harvest failed' }

& $candle @defines -out (Join-Path $wixWork 'VQEAFEngineUser.wixobj') (Join-Path $Product 'VQEAFEngineUser.wxs')
if ($LASTEXITCODE -ne 0) { throw 'candle product failed' }

& $candle @defines -out (Join-Path $wixWork 'VQEAFEngineUi.wixobj') (Join-Path $Product 'VQEAFEngineUi.wxs')
if ($LASTEXITCODE -ne 0) { throw 'candle wizard failed' }

# Heat's one-component-per-file layout under LocalAppData triggers ICE38/64/91
# even though the resulting per-user MSI installs and uninstalls cleanly.
& $light -nologo -sice:ICE38 -sice:ICE64 -sice:ICE91 -ext WixUIExtension -cultures:en-us -out $Out `
    (Join-Path $wixWork 'VQEAFEngineUser.wixobj') `
    (Join-Path $wixWork 'VQEAFEngineUi.wixobj') `
    (Join-Path $wixWork 'stage-files.wixobj')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $Out)) { throw 'WiX light failed' }

. (Join-Path $Root 'packaging\windows\installer_ui.ps1')
Assert-WizardUi -Path $Out | Out-Null

$hash = (Get-FileHash -LiteralPath $Out -Algorithm SHA256).Hash
"$hash *VQEAFEngine-1.0.0-x64-user.msi" | Set-Content -LiteralPath "$Out.sha256" -Encoding ascii
Write-Host "[DONE] $Out"
Write-Host "[SHA256] $hash"
