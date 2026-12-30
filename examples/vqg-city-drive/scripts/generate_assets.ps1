$ErrorActionPreference = 'Stop'
$Project = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Root = (Resolve-Path (Join-Path $Project '..\..')).Path
$Work = Join-Path $Project 'build\forge-tmp'
$null = Remove-Item -Recurse -Force $Work -ErrorAction SilentlyContinue
& cargo build --offline -q -p vqg-forge --manifest-path (Join-Path $Root 'Cargo.toml')
if ($LASTEXITCODE -ne 0) { throw 'vqg-forge build failed' }
& (Join-Path $Root 'target\debug\vqg-forge.exe') sprite `
    (Join-Path $Project 'specs\city-icon.pixelspec.json') `
    --out $Work --symbol city_icon
if ($LASTEXITCODE -ne 0) { throw 'city icon forge failed' }
Copy-Item (Join-Path $Work 'sheet.rgba') (Join-Path $Project 'assets\icon.rgba') -Force
Copy-Item (Join-Path $Work 'sheet.png') (Join-Path $Project 'assets\icon.png') -Force
New-Item -ItemType Directory -Path (Join-Path $Project 'src\forge\city_icon') -Force | Out-Null
Copy-Item (Join-Path $Work 'atlas.h') (Join-Path $Project 'src\forge\city_icon\atlas.h') -Force
$null = Remove-Item -Recurse -Force $Work
Write-Host 'CITY_ICON_OK'
