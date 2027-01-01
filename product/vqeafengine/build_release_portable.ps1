param(
    [switch]$SkipVerify,
    [string]$WixDir = "$PSScriptRoot\..\..\tmp\wix-portable",
    # The repo has no platform/ tree (LVGL/violet), so qeaf-sim.exe cannot be
    # rebuilt here. Reuse the newest prebuilt binary from a previous stage.
    [string]$SimSource = ''
)

# Rebuild the per-machine MSI from the CURRENT overlay.
#
# build_release.ps1 is the canonical script, but it hard-codes WiX at
# C:\Program Files (x86)\WiX Toolset v3.14\bin, which is not installed on this
# machine and cannot be installed without elevation. WiX 3.14 ships a portable
# zip, so this script takes the same steps as build_release.ps1 and only swaps
# the tool location. It exists so a release can be cut without admin rights.
#
# Everything here is derived from build_release.ps1; keep the two in step.
$ErrorActionPreference = 'Continue'
$Product = (Resolve-Path $PSScriptRoot).Path
$Root = (Resolve-Path (Join-Path $Product '..\..')).Path
$Python = Join-Path $Root '.venv\Scripts\python.exe'

$buildStamp = (Get-Date).ToString('yyyyMMdd-HHmmss')
$WorkRoot = Join-Path $Root "tmp\vqeafengine-release-$buildStamp"
$Stage = Join-Path $WorkRoot 'stage'
$PyDist = Join-Path $WorkRoot 'pyinstaller-dist'
$PyWork = Join-Path $WorkRoot 'pyinstaller-work'
$OutputDirectory = Join-Path $Root 'dist-vqeafengine'
$Installer = Join-Path $OutputDirectory 'VQEAFEngine-1.0.0-x64.msi'

function Copy-Tree([string]$Source, [string]$Destination, [string[]]$Extra = @()) {
    if (-not (Test-Path -LiteralPath $Source)) { throw "Missing source tree: $Source" }
    New-Item -ItemType Directory -Path $Destination -Force | Out-Null
    $arguments = @($Source, $Destination, '/E', '/R:1', '/W:1', '/NFL', '/NDL', '/NJH', '/NJS', '/NP') + $Extra
    $quoted = foreach ($a in $arguments) {
        if ($a -match '\s') { '"' + $a.Replace('"', '\"') + '"' } else { $a }
    }
    $copy = Start-Process -FilePath (Get-Command robocopy.exe).Source -ArgumentList ($quoted -join ' ') -Wait -PassThru -WindowStyle Hidden
    if ($copy.ExitCode -ge 8) { throw "Robocopy failed ($($copy.ExitCode)): $Source" }
}

$safePrefix = Join-Path $Root 'tmp\vqeafengine-release-'
if (-not $WorkRoot.StartsWith($safePrefix)) { throw "Unsafe work root: $WorkRoot" }
if (Test-Path -LiteralPath $WorkRoot) { throw "Work root already exists: $WorkRoot" }
New-Item -ItemType Directory -Path $Stage -Force | Out-Null
New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null

# ---- overlay -------------------------------------------------------------
Write-Host '[1/9] Prepare the branded QEAPP-only UI overlay'
$env:VQEAFENGINE_OVERLAY_DIR = Join-Path $Product "build\app-$buildStamp"
& $Python (Join-Path $Product 'prepare_app.py')
if ($LASTEXITCODE -ne 0) { throw 'Overlay preparation failed' }
$overlay = $env:VQEAFENGINE_OVERLAY_DIR
if (-not (Select-String -LiteralPath (Join-Path $overlay 'qeapp_sdk.py') -SimpleMatch '"runtime" / "VQEAFPython.exe"' -Quiet)) {
    throw 'Overlay did not switch the packaged Python host path'
}
# The whole point of this rebuild: the designer code from today must be in the
# overlay, or the MSI would ship without the token library and new components.
foreach ($required in @('ui_design_tokens.py')) {
    if (-not (Test-Path -LiteralPath (Join-Path $overlay "widgets\$required"))) {
        throw "Overlay is missing $required"
    }
}
if (-not (Select-String -LiteralPath (Join-Path $overlay 'widgets\ui_design_model.py') -SimpleMatch 'CartButton' -Quiet)) {
    throw 'Overlay ui_design_model.py has no CartButton: the overlay is stale'
}
# The StatusBar component is retired; its 24 px band token must still come
# from today's overlay, so a stale overlay cannot ship the old bar code.
if (-not (Select-String -LiteralPath (Join-Path $overlay 'widgets\ui_design_tokens.py') -SimpleMatch 'STATUS_BAR_HEIGHT' -Quiet)) {
    throw 'Overlay ui_design_tokens.py has no status bar band token: the overlay is stale'
}
if (Select-String -LiteralPath (Join-Path $overlay 'widgets\ui_design_model.py') -SimpleMatch 'island' -Quiet) {
    throw 'Overlay ui_design_model.py still references the removed Dynamic Island field'
}

# ---- freeze --------------------------------------------------------------
Write-Host '[2/9] Freeze VQEAFEngine.exe'
& $Python -m PyInstaller --noconfirm --clean --distpath $PyDist --workpath $PyWork (Join-Path $Product 'VQEAFEngine.spec')
if ($LASTEXITCODE -ne 0) { throw 'PyInstaller GUI build failed' }

$frozenApp = Join-Path $PyDist 'VQEAFEngine\app'
$pySide = Join-Path $Root '.venv\Lib\site-packages\PySide6'
foreach ($name in @('concrt140.dll','msvcp140.dll','msvcp140_1.dll','msvcp140_2.dll','msvcp140_codecvt_ids.dll','vcruntime140.dll','vcruntime140_1.dll')) {
    $source = Join-Path $pySide $name
    if (-not (Test-Path -LiteralPath $source)) { throw "PySide6 runtime incomplete: $source" }
    Copy-Item -LiteralPath $source -Destination (Join-Path $frozenApp $name) -Force
}
Get-ChildItem -LiteralPath $frozenApp -File -Filter 'icu*.dll' -ErrorAction SilentlyContinue |
    ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force }

Copy-Tree (Join-Path $PyDist 'VQEAFEngine') $Stage

# ---- restricted python host ---------------------------------------------
Write-Host '[3/9] Build the restricted Python host for the qeaf CLI'
& $Python -m PyInstaller --noconfirm --clean --onefile --console --name VQEAFPython `
    --distpath (Join-Path $Stage 'runtime') --workpath (Join-Path $PyWork 'sdk-python') `
    --specpath (Join-Path $WorkRoot 'sdk-spec') --hidden-import cryptography `
    (Join-Path $Root 'packaging\windows\vxpe_python_dispatcher.py')
if ($LASTEXITCODE -ne 0) { throw 'Restricted Python host build failed' }

# ---- payload -------------------------------------------------------------
Write-Host '[4/9] Stage templates, examples and docs'
Copy-Tree (Join-Path $Root 'template_qeapp') (Join-Path $Stage 'template_qeapp') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'template_qeapp_native') (Join-Path $Stage 'template_qeapp_native') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'template_qeapp_rust') (Join-Path $Stage 'template_qeapp_rust') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'examples\game-qeapp-native') (Join-Path $Stage 'examples\game-qeapp-native') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'examples\vqg-forge-game') (Join-Path $Stage 'examples\vqg-forge-game') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'examples\vqg-city-drive') (Join-Path $Stage 'examples\vqg-city-drive') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'libs\vqeaf-pixelfx') (Join-Path $Stage 'libs\vqeaf-pixelfx') @('/XD', 'build', '__pycache__')
# The sample built in this session ships too, so a user can open it and press Run.
$productSample = Join-Path $Root 'examples\productlist-qeapp'
if (-not (Test-Path -LiteralPath (Join-Path $productSample 'design\ui.json'))) {
    throw "Product-list sample missing: $productSample"
}
Copy-Tree $productSample (Join-Path $Stage 'examples\productlist-qeapp') @('/XD', 'build', '__pycache__')
foreach ($sub in @('design', 'src')) {
    Copy-Tree (Join-Path $productSample $sub) (Join-Path $Stage "examples\productlist-qeapp\$sub")
}
Copy-Tree (Join-Path $Root 'docs') (Join-Path $Stage 'docs') @('/XD', '__pycache__')
# Ship the canonical prompts, agent skills and Rust vqg-forge source with the IDE.
Copy-Tree (Join-Path $Root 'ai\prompts') (Join-Path $Stage 'ai\prompts') @('/XD', '__pycache__')
Copy-Tree (Join-Path $Root '.agents\skills') (Join-Path $Stage '.agents\skills') @('/XD', '__pycache__')
Copy-Tree (Join-Path $Root 'crates\vqg-forge') (Join-Path $Stage 'crates\vqg-forge') @('/XD', 'target', '__pycache__')

Write-Host '[5/9] Stage SDL: sdk, headers, game layer, simulator, zig'
$sdk = Join-Path $Root 'sdk'
if (-not (Test-Path -LiteralPath (Join-Path $sdk 'cli\qeaf.py'))) { throw "VQEAF SDK not found: $sdk" }
# The whole SDK tree is staged.
Copy-Tree $sdk (Join-Path $Stage 'sdk') @('/XD', 'build', '__pycache__', 'toolchain', 'target')

$headers = Join-Path $Root 'framework\application_api'
Copy-Tree $headers (Join-Path $Stage 'framework\application_api')
$renderHeaders = Join-Path $Root 'framework\render'
if (-not (Test-Path -LiteralPath (Join-Path $renderHeaders 'qeaf_render.h'))) { throw "Render backend headers not found: $renderHeaders" }
Copy-Tree $renderHeaders (Join-Path $Stage 'framework\render')
Copy-Item -LiteralPath (Join-Path $Product 'api\qeaf_game.h') -Destination (Join-Path $Stage 'framework\application_api\qeaf_game.h') -Force

if (-not $SimSource) {
    $SimSource = Get-ChildItem -Path (Join-Path $Root 'tmp') -Directory -Filter 'vqeafengine-release-*' -ErrorAction SilentlyContinue |
        Sort-Object Name -Descending |
        ForEach-Object { Join-Path $_.FullName 'stage\build\qeapp-simulator\qeaf-sim.exe' } |
        Where-Object { Test-Path -LiteralPath $_ } |
        Select-Object -First 1
}
if (-not $SimSource -or -not (Test-Path -LiteralPath $SimSource)) {
    throw 'qeaf-sim.exe not found; pass -SimSource or build the simulator first'
}
Write-Host "[VQEAFEngine] Simulator: $SimSource"
New-Item -ItemType Directory -Path (Join-Path $Stage 'build\qeapp-simulator') -Force | Out-Null
Copy-Item -LiteralPath $SimSource -Destination (Join-Path $Stage 'build\qeapp-simulator\qeaf-sim.exe') -Force

$zigExe = (& $Python (Join-Path $Root 'sdk\cli\qeaf.py') toolchain path) | Select-Object -Last 1
if ($LASTEXITCODE -ne 0 -or -not $zigExe) { throw 'Zig toolchain not found' }
$zigSource = Split-Path -Parent ($zigExe.Trim())
Copy-Tree $zigSource (Join-Path $Stage 'sdk\toolchain\zig') @('/XD', 'doc')

# ---- staged SDK patches -------------------------------------------------
Write-Host '[6/9] Patch the staged SDK'
& $Python (Join-Path $Product 'patch_sdk_font.py') (Join-Path $Stage 'sdk\cli\qeaf.py')
if ($LASTEXITCODE -ne 0) { throw 'patch_sdk_font failed' }
& $Python (Join-Path $Product 'patch_sdk_qenlink.py') (Join-Path $Stage 'sdk\compiler\qenlink.py')
if ($LASTEXITCODE -ne 0) { throw 'patch_sdk_qenlink failed' }
& $Python (Join-Path $Product 'patch_sdk_limits.py') $Stage
if ($LASTEXITCODE -ne 0) { throw 'patch_sdk_limits failed' }

# The .bss global fix from this session must survive into the staged linker,
# otherwise the installed designer compiles designs that cannot link.
if (-not (Select-String -LiteralPath (Join-Path $Stage 'sdk\compiler\qenlink.py') -SimpleMatch 'cat == "bss" and sym["abs"] is not None' -Quiet)) {
    throw 'Staged qenlink.py does not carry the .bss global registration fix'
}

if (-not $SkipVerify) {
    Write-Host '[7/9] Verify the staged product with a real .vqg build'
    & $Python (Join-Path $Product 'verify.py') $Stage
    if ($LASTEXITCODE -ne 0) { throw 'Release verification failed' }
} else {
    Write-Host '[7/9] Verify skipped'
}

$manifest = Get-ChildItem -LiteralPath $Stage -Recurse -File | ForEach-Object {
    [pscustomobject]@{
        path = $_.FullName.Substring($Stage.Length + 1).Replace('\', '/')
        size = $_.Length
        sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
    }
}
$manifest | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $Stage 'release-manifest.sha256.json') -Encoding utf8

# ---- MSI ----------------------------------------------------------------
Write-Host '[8/9] Harvest and compile the MSI (portable WiX)'
$heat = Join-Path $WixDir 'heat.exe'
$candle = Join-Path $WixDir 'candle.exe'
$light = Join-Path $WixDir 'light.exe'
foreach ($tool in @($heat, $candle, $light)) {
    if (-not (Test-Path -LiteralPath $tool)) { throw "WiX tool missing: $tool" }
}
$wixWork = Join-Path $WorkRoot 'wix'
New-Item -ItemType Directory -Path $wixWork -Force | Out-Null
$harvest = Join-Path $wixWork 'stage-files.wxs'

& $heat dir $Stage -cg VQEAFEngineFiles -dr INSTALLFOLDER -srd -sreg -gg -ke -var var.StageDir -out $harvest
if ($LASTEXITCODE -ne 0) { throw 'WiX heat failed' }

$defines = @('-nologo', '-arch', 'x64', "-dStageDir=$Stage", "-dProjectRoot=$Root")
& $candle @defines -out (Join-Path $wixWork 'stage-files.wixobj') $harvest
if ($LASTEXITCODE -ne 0) { throw 'candle harvest failed' }
& $candle @defines -out (Join-Path $wixWork 'VQEAFEngine.wixobj') (Join-Path $Product 'VQEAFEngine.wxs')
if ($LASTEXITCODE -ne 0) { throw 'candle product failed' }
& $candle @defines -out (Join-Path $wixWork 'VQEAFEngineUi.wixobj') (Join-Path $Product 'VQEAFEngineUi.wxs')
if ($LASTEXITCODE -ne 0) { throw 'candle wizard failed' }

# ICE60 fires on every bundled .ttf/font-like data file; skipping it avoids
# tens of thousands of warnings and cuts light.exe validation time dramatically.
& $light -nologo -sice:ICE60 -sice:ICE61 -ext WixUIExtension -cultures:en-us -out $Installer `
    (Join-Path $wixWork 'VQEAFEngine.wixobj') `
    (Join-Path $wixWork 'VQEAFEngineUi.wixobj') `
    (Join-Path $wixWork 'stage-files.wixobj')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $Installer)) { throw 'WiX light failed' }

Write-Host '[9/9] Record the release'
$hash = (Get-FileHash -LiteralPath $Installer -Algorithm SHA256).Hash
"$hash *$(Split-Path -Leaf $Installer)" | Set-Content -LiteralPath "$Installer.sha256" -Encoding ascii
$size = (Get-Item -LiteralPath $Installer).Length
Write-Host "[VQEAFEngine] MSI  : $Installer"
Write-Host "[VQEAFEngine] SIZE : $size bytes"
Write-Host "[VQEAFEngine] SHA  : $hash"
Write-Host "[VQEAFEngine] STAGE: $Stage"

# Build receipt: the hashes install-vqeafengine.cmd verifies before and after it
# installs. Without it the installer has to hard-code one particular fix to look
# for, which is how an earlier release shipped a stale StatusBar while reporting
# success. Written here so every future build is verified for what it actually is.
$payloadExe = Join-Path $Stage 'VQEAFEngine.exe'
$receiptPath = Join-Path $OutputDirectory 'VQEAFEngine-1.0.0-x64.build.json'
$receipt = [ordered]@{
    product = 'VQEAFEngine'
    version = '1.0.0'
    built   = (Get-Date).ToString('o')
    note    = 'Read by install-vqeafengine.cmd to verify the MSI and the installed exe.'
    msi     = [ordered]@{
        file       = Split-Path -Leaf $Installer
        bytes      = $size
        sha256     = $hash.ToLowerInvariant()
        scope      = 'perMachine'
        installDir = 'C:\Program Files\VQEAFEngine'
    }
    payload = [ordered]@{
        file   = 'VQEAFEngine.exe'
        bytes  = (Get-Item -LiteralPath $payloadExe).Length
        sha256 = (Get-FileHash -LiteralPath $payloadExe -Algorithm SHA256).Hash.ToLowerInvariant()
        stage  = (Split-Path -Leaf $WorkRoot) + '\stage'
    }
}
$receipt | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $receiptPath -Encoding utf8
Write-Host "[VQEAFEngine] RECEIPT: $receiptPath"

'MSI_OK'
