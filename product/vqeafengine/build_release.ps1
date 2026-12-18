param([switch]$SkipVerify)

# Native toolchains (PyInstaller, WiX, robocopy) legitimately write progress to
# stderr. With 'Stop', Windows PowerShell 5.1 turns that output into a terminating
# NativeCommandError even when the process exits 0. Every native call below
# checks $LASTEXITCODE explicitly, so keep stderr non-terminating.
$ErrorActionPreference = 'Continue'
$Product = (Resolve-Path $PSScriptRoot).Path
$Root = (Resolve-Path (Join-Path $Product '..\..')).Path
$Python = Join-Path $Root '.venv\Scripts\python.exe'
# Use a fresh work root per build. Bulk deletion of an existing tree is blocked
# by this machine's safe-delete guard, and mixing stale objects into a release
# is a bad idea anyway.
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

Write-Host '[VQEAFEngine] Prepare branded QEAPP-only UI overlay'
$stamp = (Get-Date).ToString('yyyyMMdd-HHmmss')
$env:VQEAFENGINE_OVERLAY_DIR = Join-Path $Product "build\app-$stamp"
& $Python (Join-Path $Product 'prepare_app.py')
if ($LASTEXITCODE -ne 0) { throw 'Overlay preparation failed' }
$overlay = $env:VQEAFENGINE_OVERLAY_DIR
if (-not (Select-String -LiteralPath (Join-Path $overlay 'qeapp_sdk.py') -SimpleMatch '"runtime" / "VQEAFPython.exe"' -Quiet)) {
    throw 'Overlay did not switch the packaged Python host path'
}

Write-Host '[VQEAFEngine] Freeze VQEAFEngine.exe'
& $Python -m PyInstaller --noconfirm --clean --distpath $PyDist --workpath $PyWork (Join-Path $Product 'VQEAFEngine.spec')
if ($LASTEXITCODE -ne 0) { throw 'PyInstaller GUI build failed' }

# PySide6 QtCore needs the MSVC runtime that ships with PySide6 as the first-search copy.
$frozenApp = Join-Path $PyDist 'VQEAFEngine\app'
$pySide = Join-Path $Root '.venv\Lib\site-packages\PySide6'
foreach ($name in @('concrt140.dll','msvcp140.dll','msvcp140_1.dll','msvcp140_2.dll','msvcp140_codecvt_ids.dll','vcruntime140.dll','vcruntime140_1.dll')) {
    $source = Join-Path $pySide $name
    if (-not (Test-Path -LiteralPath $source)) { throw "PySide6 runtime incomplete: $source" }
    Copy-Item -LiteralPath $source -Destination (Join-Path $frozenApp $name) -Force
}
# Qt expects Windows' unversioned ICU shim, not a versioned third-party copy.
Get-ChildItem -LiteralPath $frozenApp -File -Filter 'icu*.dll' -ErrorAction SilentlyContinue |
    ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force }

Copy-Tree (Join-Path $PyDist 'VQEAFEngine') $Stage

Write-Host '[VQEAFEngine] Build restricted Python host for the qeaf CLI'
& $Python -m PyInstaller --noconfirm --clean --onefile --console --name VQEAFPython `
    --distpath (Join-Path $Stage 'runtime') --workpath (Join-Path $PyWork 'sdk-python') `
    --specpath (Join-Path $WorkRoot 'sdk-spec') --hidden-import cryptography `
    (Join-Path $Root 'packaging\windows\vxpe_python_dispatcher.py')
if ($LASTEXITCODE -ne 0) { throw 'Restricted Python host build failed' }

Write-Host '[VQEAFEngine] Stage QEAPP SDK, templates and simulator'
Copy-Tree (Join-Path $Root 'template_qeapp') (Join-Path $Stage 'template_qeapp') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'template_qeapp_native') (Join-Path $Stage 'template_qeapp_native') @('/XD', 'build', '__pycache__')
# The Rust scaffold is what "QEAPP native — Rust" in the New Project dialog
# copies. Without it staged, that dialog option throws Missing template.
Copy-Tree (Join-Path $Root 'template_qeapp_rust') (Join-Path $Stage 'template_qeapp_rust') @('/XD', 'build', '__pycache__')
# The game demo is the shipped reference project for qeaf_game.h. It is staged
# so a user can open it and press Run without any art or level assets.
$gameExample = Join-Path $Root 'examples\game-qeapp-native'
if (-not (Test-Path -LiteralPath $gameExample)) { throw "Game demo project missing: $gameExample" }
Copy-Tree $gameExample (Join-Path $Stage 'examples\game-qeapp-native') @('/XD', 'build', '__pycache__')
Copy-Tree (Join-Path $Root 'docs') (Join-Path $Stage 'docs') @('/XD', '__pycache__')

# The SDK, the ABI headers and the simulator are first-party parts of this repo.
# Older builds copied them out of a companion OS checkout (D:\QEAFIVELS-Os);
# that tree is gone, so the repo is now the source of truth and $VQEAF_OS_ROOT
# only has to supply the prebuilt simulator if sdk/ lacks one.
$qeafOs = $env:VQEAF_OS_ROOT
if ($qeafOs) {
    Write-Host "[VQEAFEngine] Using external OS root for the simulator: $qeafOs"
} else {
    $qeafOs = $Root
}

$sdk = Join-Path $Root 'sdk'
if (-not (Test-Path -LiteralPath (Join-Path $sdk 'cli\qeaf.py'))) {
    throw "VQEAF SDK not found in the repo: $sdk (expected sdk\cli\qeaf.py)"
}
Copy-Tree $sdk (Join-Path $Stage 'sdk') @('/XD', 'build', '__pycache__', 'toolchain', 'target')
# sdk was copied whole above, so the staged compiler is sdk\cli\vqea.py itself.
# product\vqeafengine\vqea.py is now only a forwarder for source checkouts and
# must not overwrite the real module.
if (-not (Test-Path -LiteralPath (Join-Path $Stage 'sdk\cli\vqea.py'))) { throw 'VQEA compiler staging failed' }
$headers = Join-Path $Root 'framework\application_api'
if (-not (Test-Path -LiteralPath (Join-Path $headers 'qeaf_api.h'))) { throw "QEAPP headers not found: $headers" }
Copy-Tree $headers (Join-Path $Stage 'framework\application_api')
$renderHeaders = Join-Path $Root 'framework\render'
if (-not (Test-Path -LiteralPath (Join-Path $renderHeaders 'qeaf_render.h'))) { throw "Render backend headers not found: $renderHeaders" }
Copy-Tree $renderHeaders (Join-Path $Stage 'framework\render')

# VQGraphies is the vendored UI library in libs\vqgraphies. sdk\compiler\vqg.py
# resolves it from the SDK root (Path(__file__).parents[2]), so the installed
# product needs it next to sdk\ or `qeaf build` with "libraries": ["vqgraphies"]
# and `qeaf vqe pack` fail on a machine without the source checkout.
Write-Host '[VQEAFEngine] Stage the VQGraphies library sources'
$vqg = Join-Path $Root 'libs\vqgraphies'
foreach ($rel in @('include\vqeabi\vqeabi.h', 'engine\vqe_font.c', 'src\vqeabi_rt.c', 'VENDOR.md')) {
    if (-not (Test-Path -LiteralPath (Join-Path $vqg $rel))) { throw "VQGraphies source incomplete: $vqg\$rel" }
}
Copy-Tree $vqg (Join-Path $Stage 'libs\vqgraphies') @('/XD', '__pycache__')
$stagedVqg = Join-Path $Stage 'libs\vqgraphies'
foreach ($rel in @('include\vqeabi\vqeabi.h', 'engine\vqe_font.c', 'src\vqeabi_rt.c', 'include\vqg\vqg.h')) {
    if (-not (Test-Path -LiteralPath (Join-Path $stagedVqg $rel))) { throw "Staged VQGraphies is missing $rel" }
}
if (-not (Test-Path -LiteralPath (Join-Path $Stage 'sdk\tools\vqe.py'))) { throw 'Staged SDK is missing tools\vqe.py' }

# qeaf_game.h is ours, not the OS's: the OS ships only the ABI table and the
# Material helper layer, and the game engine is a VQEAFEngine feature. It must
# live next to qeaf_material.h because qecompile.py resolves #include against
# <stage>/framework/application_api, so a project gets it with no -I flag.
Write-Host '[VQEAFEngine] Stage the qeaf_game.h engine layer'
$gameHeader = Join-Path $Product 'api\qeaf_game.h'
if (-not (Test-Path -LiteralPath $gameHeader)) { throw "Game engine header missing: $gameHeader" }
Copy-Item -LiteralPath $gameHeader -Destination (Join-Path $Stage 'framework\application_api\qeaf_game.h') -Force
$stagedGame = Join-Path $Stage 'framework\application_api\qeaf_game.h'
foreach ($token in @('qeaf_app_api_v6', 'qeaf_g_tick', 'qeaf_g_atlas_init', 'qeaf_g_scene_update')) {
    if (-not (Select-String -LiteralPath $stagedGame -SimpleMatch $token -Quiet)) {
        throw "Staged qeaf_game.h is missing $token"
    }
}

# qeaf_game3d.h is the same kind of artefact: the OS ships the ABI table, and
# the 2.5D/3D layer is a VQEAFEngine feature. It has to sit next to
# qeaf_game.h in framework\application_api because qecompile.py resolves
# #include against that directory, so a project gets it with no -I flag.
Write-Host '[VQEAFEngine] Stage the qeaf_game3d.h engine layer'
$game3dHeader = Join-Path $Product 'api\qeaf_game3d.h'
if (-not (Test-Path -LiteralPath $game3dHeader)) { throw "3D engine header missing: $game3dHeader" }
Copy-Item -LiteralPath $game3dHeader -Destination (Join-Path $Stage 'framework\application_api\qeaf_game3d.h') -Force
$staged3d = Join-Path $Stage 'framework\application_api\qeaf_game3d.h'
foreach ($token in @('qeaf_g3_camera_t', 'qeaf_g3_draw_mesh', 'qeaf_g3_draw_billboards',
                     'qeaf_g3_iso_project', 'qeaf_g3_particles_burst', 'qeaf_g3_present')) {
    if (-not (Select-String -LiteralPath $staged3d -SimpleMatch $token -Quiet)) {
        throw "Staged qeaf_game3d.h is missing $token"
    }
}
$sim = Join-Path $qeafOs 'build\qeapp-simulator\qeaf-sim.exe'
if (-not (Test-Path -LiteralPath $sim)) { throw "qeaf-sim.exe not built: $sim" }
New-Item -ItemType Directory -Path (Join-Path $Stage 'build\qeapp-simulator') -Force | Out-Null
$stagedSim = Join-Path $Stage 'build\qeapp-simulator\qeaf-sim.exe'
Copy-Item -LiteralPath $sim -Destination $stagedSim -Force

# The prebuilt simulator refuses a module whose arena exceeds 2 MiB, but the
# device accepts far more (QEAPP_NATIVE_MAX). Its sources are no longer in this
# repo, so the bound cannot be fixed at the origin -- raise it in the shipped
# binary instead, then read it back so a failed patch stops the build rather
# than shipping a simulator that rejects modules the phone runs.
Write-Host '[VQEAFEngine] Raise the simulator module arena bound to the device limit'
& $Python (Join-Path $Root 'sdk\tools\sim_arena_bound.py') --raise $stagedSim
if ($LASTEXITCODE -ne 0) { throw 'Raising the simulator arena bound failed' }
$boundLine = (& $Python (Join-Path $Root 'sdk\tools\sim_arena_bound.py') --show $stagedSim) | Select-Object -Last 1
Write-Host "[VQEAFEngine] $boundLine"
# The release must cover at least the 8 MiB device floor; this repo's simulator
# is patched to 256 MiB, so accept any value at or above the floor instead of
# pinning one number that goes stale whenever the bound is raised.
$boundBytes = if ($boundLine -match '(\d+) bytes') { [int64]$Matches[1] } else { 0 }
if ($boundBytes -lt 8388608) {
    throw "Staged simulator arena bound is $boundBytes bytes, below the 8 MiB device floor: $boundLine"
}

# Zig is tooling, not source: resolve it through the SDK (env ZIG, a repo
# toolchain, or the per-user cache that `qeaf toolchain install` fills) and copy
# whatever it finds into the stage so the installed product can build offline.
Write-Host '[VQEAFEngine] Stage the Zig toolchain'
$zigExe = (& $Python (Join-Path $Root 'sdk\cli\qeaf.py') toolchain path) | Select-Object -Last 1
if ($LASTEXITCODE -ne 0 -or -not $zigExe) {
    throw "Zig toolchain not found. Run `python sdk\cli\qeaf.py toolchain install` or set `$env:ZIG."
}
$zigSource = Split-Path -Parent ($zigExe.Trim())
Write-Host "[VQEAFEngine] Zig: $zigExe"
Copy-Tree $zigSource (Join-Path $Stage 'sdk\toolchain\zig') @('/XD', 'doc')

# The SDK wheel inside QEAFIVELS-Os predates the per-app font selector. Without
# this step the Python build accepts any manifest.font value, ships the package,
# and the Rust engine then rejects it with MANIFEST_INVALID at run time. Keep the
# Python and Rust validators in agreement so a green build means a runnable app.
Write-Host '[VQEAFEngine] Teach staged SDK to validate manifest.font'
& $Python (Join-Path $Product 'patch_sdk_font.py') (Join-Path $Stage 'sdk\cli\qeaf.py')
if ($LASTEXITCODE -ne 0) { throw 'Patching the staged SDK for manifest.font failed' }
if (-not (Select-String -LiteralPath (Join-Path $Stage 'sdk\cli\qeaf.py') -SimpleMatch 'font must be one of' -Quiet)) {
    throw 'Staged SDK still lacks the manifest.font validation branch'
}

# The staged .qen linker patches PC-relative relocations at a blob-local offset
# while symbol values are image-relative. For .text the two coincide, so only
# pointer tables in .rodata were wrong: `static const char *names[]` in the
# generated design code was off by len(code), and the app segfaulted on the
# first page switch. Fix it before verify.py proves the stage runs.
Write-Host '[VQEAFEngine] Fix PC-relative relocation in the staged .qen linker'
& $Python (Join-Path $Product 'patch_sdk_qenlink.py') (Join-Path $Stage 'sdk\compiler\qenlink.py')
if ($LASTEXITCODE -ne 0) { throw 'Patching the staged .qen linker failed' }
if (-not (Select-String -LiteralPath (Join-Path $Stage 'sdk\compiler\qenlink.py') -SimpleMatch 'image_place = place + bases[cat]' -Quiet)) {
    throw 'Staged .qen linker still resolves PC-relative relocations in blob space'
}

# The staged SDK hard-codes the on-device 512 KiB / 32-entry .qeapp ceilings. Those
# numbers describe a package held in device RAM; on the desktop the package is a
# file, and a project carrying an image library blows past 512 KiB before anything
# runs. Make the two ceilings env-driven (defaults unchanged) so the library
# builds. vqea.py sets VQEAF_QEAPP_MAX_* when it lifts its own limits.
Write-Host '[VQEAFEngine] Make staged .qeapp size ceilings env-driven'
& $Python (Join-Path $Product 'patch_sdk_limits.py') $Stage
if ($LASTEXITCODE -ne 0) { throw 'Patching the staged SDK size ceilings failed' }
foreach ($pair in @(
    @('sdk\qeapp\package.py', 'VQEAF_QEAPP_MAX_BYTES'),
    @('sdk\compiler\qecompile.py', 'VQEAF_QEAPP_MAX_BYTES')
)) {
    if (-not (Select-String -LiteralPath (Join-Path $Stage $pair[0]) -SimpleMatch $pair[1] -Quiet)) {
        throw "Staged SDK file still hard-codes the package ceiling: $($pair[0])"
    }
}

if (-not $SkipVerify) {
    Write-Host '[VQEAFEngine] Verify staged product with a real .qeapp build'
    & $Python (Join-Path $Product 'verify.py') $Stage
    if ($LASTEXITCODE -ne 0) { throw 'VQEAFEngine release verification failed' }
}

$manifest = Get-ChildItem -LiteralPath $Stage -Recurse -File | ForEach-Object {
    [pscustomobject]@{
        path = $_.FullName.Substring($Stage.Length + 1).Replace('\', '/')
        size = $_.Length
        sha256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
    }
}
$manifest | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $Stage 'release-manifest.sha256.json') -Encoding utf8

Write-Host '[VQEAFEngine] Harvest and compile MSI'
# WiX 3.14 is not installed system-wide on every build machine. Resolve it in
# order: $env:WIX314_BIN (explicit override), the installed toolset, then the
# extracted NuGet payload under tmp\wix314 (works without Administrator).
$wix3 = $env:WIX314_BIN
if (-not $wix3) {
    foreach ($candidate in @(
        'C:\Program Files (x86)\WiX Toolset v3.14\bin',
        'C:\Program Files\WiX Toolset v3.14\bin',
        (Join-Path $Root 'tmp\wix314\unpacked\tools')
    )) {
        if (Test-Path -LiteralPath (Join-Path $candidate 'candle.exe')) { $wix3 = $candidate; break }
    }
}
if (-not $wix3) {
    throw 'WiX 3.14 not found. Install it, set $env:WIX314_BIN, or extract the WiX 3.14.1 NuGet package into tmp\wix314\unpacked\tools'
}
Write-Host "[VQEAFEngine] WiX: $wix3"
$heat = Join-Path $wix3 'heat.exe'
$candle = Join-Path $wix3 'candle.exe'
$light = Join-Path $wix3 'light.exe'
foreach ($tool in @($heat, $candle, $light)) {
    if (-not (Test-Path -LiteralPath $tool)) { throw "WiX 3.14 missing: $tool" }
}
$wixWork = Join-Path $WorkRoot 'wix'
New-Item -ItemType Directory -Path $wixWork -Force | Out-Null
$harvest = Join-Path $wixWork 'stage-files.wxs'
& $heat dir $Stage -cg VQEAFEngineFiles -dr INSTALLFOLDER -srd -sreg -gg -ke -var var.StageDir -out $harvest
if ($LASTEXITCODE -ne 0) { throw 'WiX heat failed' }
$defines = @('-nologo', '-arch', 'x64', "-dStageDir=$Stage", "-dProjectRoot=$Root")
& $candle @defines -out (Join-Path $wixWork 'stage-files.wixobj') $harvest
if ($LASTEXITCODE -ne 0) { throw 'WiX candle harvest failed' }
& $candle @defines -out (Join-Path $wixWork 'VQEAFEngine.wixobj') (Join-Path $Product 'VQEAFEngine.wxs')
if ($LASTEXITCODE -ne 0) { throw 'WiX candle product failed' }
& $candle @defines -out (Join-Path $wixWork 'VQEAFEngineUi.wixobj') (Join-Path $Product 'VQEAFEngineUi.wxs')
if ($LASTEXITCODE -ne 0) { throw 'WiX candle wizard failed' }
& $light -nologo -ext WixUIExtension -cultures:en-us -out $Installer `
    (Join-Path $wixWork 'VQEAFEngine.wixobj') `
    (Join-Path $wixWork 'VQEAFEngineUi.wixobj') `
    (Join-Path $wixWork 'stage-files.wixobj')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $Installer)) { throw 'WiX light failed' }

. (Join-Path $Root 'packaging\windows\installer_ui.ps1')
Assert-WizardUi -Path $Installer | Out-Null
$hash = (Get-FileHash -LiteralPath $Installer -Algorithm SHA256).Hash
"$hash *VQEAFEngine-1.0.0-x64.msi" | Set-Content -LiteralPath "$Installer.sha256" -Encoding ascii
Write-Host "[DONE] $Installer"
Write-Host "[SHA256] $hash"

# Build receipt: the hashes install-vqeafengine.cmd / install_vqeafengine.ps1
# verify before and after installing. Without it the installer would have to
# hard-code one particular fix to look for, which is how an earlier release
# shipped a stale StatusBar while still reporting success.
$payloadExe = Join-Path $Stage 'VQEAFEngine.exe'
$receiptPath = Join-Path $OutputDirectory 'VQEAFEngine-1.0.0-x64.build.json'
$receipt = [ordered]@{
    product = 'VQEAFEngine'
    version = '1.0.0'
    built   = (Get-Date).ToString('o')
    note    = 'Read by install-vqeafengine.cmd to verify the MSI and the installed exe.'
    msi     = [ordered]@{
        file       = Split-Path -Leaf $Installer
        bytes      = (Get-Item -LiteralPath $Installer).Length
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
# No BOM: install-vqeafengine.cmd reads this with ConvertFrom-Json, which throws
# on a UTF-8 BOM ("Unexpected UTF-8 BOM ... line 1 column 1"). Windows PowerShell
# 5.1 has no -Encoding utf8NoBOM, so write the bytes explicitly.
$receiptJson = $receipt | ConvertTo-Json -Depth 4
[System.IO.File]::WriteAllText($receiptPath, $receiptJson, (New-Object System.Text.UTF8Encoding($false)))
Write-Host "[RECEIPT] $receiptPath"
