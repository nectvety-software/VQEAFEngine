# Rebuild the MSI from an ALREADY PREPARED overlay, skipping prepare_app.py.
#
# On this machine every new file costs ~30s (Defender/sandbox penalty), so
# re-copying the ~1500 static assets on every UI tweak is not viable. The
# overlay at build\app is the same tree prepare_app.py produces; this script
# only re-freezes it and re-harvests the MSI.
$ErrorActionPreference = 'Continue'
$Product = (Resolve-Path $PSScriptRoot).Path
$Root = (Resolve-Path (Join-Path $Product '..\..')).Path
$Python = Join-Path $Root '.venv\Scripts\python.exe'

$overlay = Join-Path $Product 'build\app'
if (-not (Test-Path (Join-Path $overlay 'main.py'))) { throw "Overlay missing: $overlay" }

$buildStamp = (Get-Date).ToString('yyyyMMdd-HHmmss')
$WorkRoot = Join-Path $Root "tmp\vqeafengine-repack-$buildStamp"
$Stage = Join-Path $WorkRoot 'stage'
$PyDist = Join-Path $WorkRoot 'pyinstaller-dist'
$PyWork = Join-Path $WorkRoot 'pyinstaller-work'
$OutputDirectory = Join-Path $Root 'dist-vqeafengine'
$Installer = Join-Path $OutputDirectory 'VQEAFEngine-1.0.0-x64.msi'

$safePrefix = Join-Path $Root 'tmp\vqeafengine-repack-'
if (-not $WorkRoot.StartsWith($safePrefix)) { throw "Unsafe work root: $WorkRoot" }
New-Item -ItemType Directory -Path $Stage -Force | Out-Null

Write-Host "[VQEAFEngine] Freeze overlay $overlay"
$env:VQEAFENGINE_OVERLAY_DIR = $overlay
& $Python -m PyInstaller --noconfirm --clean --distpath $PyDist --workpath $PyWork (Join-Path $Product 'VQEAFEngine.spec')
if ($LASTEXITCODE -ne 0) { throw 'PyInstaller GUI build failed' }

$frozenApp = Join-Path $PyDist 'VQEAFEngine'
$pySide = Join-Path $Root '.venv\Lib\site-packages\PySide6'
foreach ($name in @('concrt140.dll','msvcp140.dll','msvcp140_1.dll','msvcp140_2.dll','msvcp140_codecvt_ids.dll','vcruntime140.dll','vcruntime140_1.dll')) {
    $source = Join-Path $pySide $name
    if (-not (Test-Path -LiteralPath $source)) { throw "PySide6 runtime incomplete: $source" }
    Copy-Item -LiteralPath $source -Destination (Join-Path $frozenApp $name) -Force
}
Get-ChildItem -LiteralPath (Join-Path $frozenApp 'app') -File -Filter 'icu*.dll' -ErrorAction SilentlyContinue |
    ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force }

Write-Host '[VQEAFEngine] Stage frozen app'
& robocopy $frozenApp $Stage /E /R:1 /W:1 /NFL /NDL /NJH /NJS /NP /MT:8 | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy stage failed ($LASTEXITCODE)" }

# Reuse the restricted Python host and the SDK/sim/zig payload from a COMPLETE
# previous release. "Newest" is wrong here: a build that was interrupted leaves
# an empty stage behind, and selecting it produced a 67 MB MSI with no SDK.
$prev = Get-ChildItem -Path (Join-Path $Root 'tmp') -Directory -Filter 'vqeafengine-release-*' -ErrorAction SilentlyContinue |
    Sort-Object Name -Descending |
    Where-Object {
        (Test-Path -LiteralPath (Join-Path $_.FullName 'stage\runtime\VQEAFPython.exe')) -and
        (Test-Path -LiteralPath (Join-Path $_.FullName 'stage\sdk\cli\qeaf.py')) -and
        (Test-Path -LiteralPath (Join-Path $_.FullName 'stage\sdk\toolchain\zig\zig.exe')) -and
        (Test-Path -LiteralPath (Join-Path $_.FullName 'stage\build\qeapp-simulator\qeaf-sim.exe'))
    } |
    Select-Object -First 1
if (-not $prev) { throw 'No COMPLETE previous release stage found (need runtime, sdk, zig, qeaf-sim)' }
Write-Host "[VQEAFEngine] Reusing payload from $($prev.Name)"
$prevStage = Join-Path $prev.FullName 'stage'
foreach ($rel in @('runtime', 'sdk', 'framework', 'build', 'template_qeapp', 'template_qeapp_native', 'examples', 'docs')) {
    $src = Join-Path $prevStage $rel
    if (-not (Test-Path -LiteralPath $src)) { throw "Payload missing in $($prev.Name): $rel" }
    Write-Host "[VQEAFEngine] Reuse $rel"
    & robocopy $src (Join-Path $Stage $rel) /E /R:1 /W:1 /NFL /NDL /NJH /NJS /NP /MT:8 | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy $rel failed ($LASTEXITCODE)" }
}

# The game engine header and its demo project are VQEAFEngine files that live
# in the repo, not in the OS tree, so a repack must refresh them from source
# rather than trust whatever the previous stage happened to carry. This has to
# run AFTER the payload copy above, which is what creates sdk/ and docs/.
Write-Host '[VQEAFEngine] Refresh repo-owned files from source'
$owned = @(
    @((Join-Path $Product 'vqea.py'), (Join-Path $Stage 'sdk\cli\vqea.py')),
    @((Join-Path $Root 'docs\GAME_ENGINE.md'), (Join-Path $Stage 'docs\GAME_ENGINE.md'))
)
foreach ($pair in $owned) {
    if (-not (Test-Path -LiteralPath $pair[0])) { throw "Repo file missing: $($pair[0])" }
    Copy-Item -LiteralPath $pair[0] -Destination $pair[1] -Force
}
Copy-Item -LiteralPath (Join-Path $Product 'api\qeaf_game.h') `
    -Destination (Join-Path $Stage 'framework\application_api\qeaf_game.h') -Force
foreach ($check in @(
    (Join-Path $Stage 'framework\application_api\qeaf_game.h'),
    (Join-Path $Stage 'examples\game-qeapp-native\src\main.c'),
    (Join-Path $Stage 'sdk\cli\vqea.py'),
    (Join-Path $Stage 'docs\GAME_ENGINE.md')
)) {
    if (-not (Test-Path -LiteralPath $check)) { throw "Stage is missing $check" }
}
if (-not (Select-String -LiteralPath (Join-Path $Stage 'framework\application_api\qeaf_game.h') `
        -SimpleMatch 'qeaf_g_resolve_solids' -Quiet)) {
    throw 'Staged qeaf_game.h is stale (no qeaf_g_resolve_solids)'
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
$wix3 = 'C:\Program Files (x86)\WiX Toolset v3.14\bin'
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
