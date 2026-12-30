param(
    [string]$ForgeExe = ''
)

# Regenerate all baked RGB565 art for the sample game with crates/vqg-forge.
# Run from anywhere; outputs into this project's src/forge and assets/forge.
$ErrorActionPreference = 'Stop'
$Project = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$Root = (Resolve-Path (Join-Path $Project '..\..')).Path
if (-not $ForgeExe) {
    & cargo build --offline -q -p vqg-forge --manifest-path (Join-Path $Root 'Cargo.toml')
    if ($LASTEXITCODE -ne 0) { throw 'vqg-forge build failed' }
    $ForgeExe = Join-Path $Root 'target\debug\vqg-forge.exe'
}
$Work = Join-Path $Project 'build\forge-tmp'
$null = Remove-Item -Recurse -Force $Work -ErrorAction SilentlyContinue
$null = New-Item -ItemType Directory -Path $Work -Force

function Copy-Headers([string]$Name) {
    $src = Join-Path $Work $Name
    $dst = Join-Path $Project "src\forge\$Name"
    $null = New-Item -ItemType Directory -Path $dst -Force
    Get-ChildItem -LiteralPath $src -Filter '*.h' | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $dst -Force
    }
    $preview = Join-Path $Project "assets\forge\$Name"
    $null = New-Item -ItemType Directory -Path $preview -Force
    Get-ChildItem -LiteralPath $src -File | Where-Object { $_.Extension -ne '.h' } | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $preview -Force
    }
}

& $ForgeExe sprite (Join-Path $Project 'specs\icon.pixelspec.json') --out (Join-Path $Work 'icon') --symbol forge_icon
if ($LASTEXITCODE -ne 0) { throw 'icon forge failed' }
$null = New-Item -ItemType Directory -Path (Join-Path $Project 'assets') -Force
Copy-Item -LiteralPath (Join-Path $Work 'icon\sheet.rgba') -Destination (Join-Path $Project 'assets\icon.rgba') -Force
Copy-Headers 'icon'

& $ForgeExe sprite (Join-Path $Project 'specs\player.pixelspec.json') --out (Join-Path $Work 'player') --symbol forge_player
if ($LASTEXITCODE -ne 0) { throw 'player forge failed' }
Copy-Headers 'player'

& $ForgeExe anim (Join-Path $Project 'specs\hero.anim.json') --rig (Join-Path $Project 'specs\hero.rig.svg') --out (Join-Path $Work 'hero') --symbol forge_hero
if ($LASTEXITCODE -ne 0) { throw 'hero anim forge failed' }
Copy-Headers 'hero'

& $ForgeExe map (Join-Path $Project 'specs\meadow-layout.json') --out (Join-Path $Work 'meadow') --symbol forge_meadow
if ($LASTEXITCODE -ne 0) { throw 'meadow map forge failed' }
Copy-Headers 'meadow'

& $ForgeExe fx (Join-Path $Project 'specs\slash.fx.json') --out (Join-Path $Work 'fx') --symbol forge_fx
if ($LASTEXITCODE -ne 0) { throw 'fx forge failed' }
Copy-Headers 'fx'

$null = Remove-Item -Recurse -Force $Work
Write-Host 'FORGE_ASSETS_OK'
