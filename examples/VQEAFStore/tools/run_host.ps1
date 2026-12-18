<#
.SYNOPSIS
Chay mot goi .qeapp voi moi ABI (2-9) tren runtime day du cua LinuxViolet qua WSL.

.DESCRIPTION
qeaf-sim.exe cua VQEAFEngine chi ho tro ABI v6 va source cua no da khong con
trong repo, nen khong the "cap nhat" binary do. Runtime LinuxViolet
(tools/qeaf) ho tro ABI 2-9 va da co san source; script nay build ban x86_64
(qeaf-run-host) trong WSL mot lan, roi chay package headless voi:
  - QEAF_TEST_TOUCHES : chuoi cham theo toa do canvas 720x1560
  - QEAF_TEST_TICKS / QEAF_TICK_MS : tick on_tick xac dinh
  - QEAF_SNAPSHOT    : xuat anh canvas ra PNG

.PARAMETER Package
Duong dan .qeapp (x86_64). Mac dinh build\releases\vqeaf-store-x86_64.qeapp.
Build bang: python sdk\cli\qeaf.py build <project> --target x86_64

.PARAMETER Touches
Vi du "134,1428,1;134,1428,0" (nhan nut Lam moi). Bo trong = khong cham.

.PARAMETER Ticks
So lan goi on_tick. 0 = khong goi.

.PARAMETER TickMs
Buoc thoi gian gia lap giua cac tick (ms).

.PARAMETER Screenshot
Duong dan PNG de luu khung hinh cuoi. Mac dinh trong $env:TEMP.

.PARAMETER CatalogServer
Khoi dong tools/catalog_server.py (cong -CatalogPort, mac dinh 8099) trong
cung phien WSL truoc khi chay app, roi tat sau khi chup anh. Dung de thu
luong tai catalog qua ABI v9 trong VQEAF Store.

.EXAMPLE
powershell -File tools\run_host.ps1 -Touches "134,1428,1;134,1428,0" -Ticks 14000 -TickMs 1
#>
[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$Package = "build\releases\vqeaf-store-x86_64.qeapp",
    [string]$Touches = "",
    [int]$Ticks = 0,
    [int]$TickMs = 16,
    [string]$Screenshot = "",
    [switch]$CatalogServer,
    [int]$CatalogPort = 8099
)

$ErrorActionPreference = "Stop"

function Resolve-FullPath([string]$Path) {
    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path)
    }
    return [System.IO.Path]::GetFullPath((Join-Path (Get-Location).Path $Path))
}

function To-WslPath([string]$WindowsPath) {
    # /mnt/<drive>/... - converted here instead of wslpath because backslashes
    # do not survive the round trip through wsl.exe argument parsing.
    $unix = $WindowsPath -replace '\\', '/'
    if ($unix -match '^([A-Za-z]):/(.*)$') {
        return "/mnt/" + $Matches[1].ToLowerInvariant() + "/" + $Matches[2]
    }
    return $unix
}

$packagePath = Resolve-FullPath $Package
if (-not (Test-Path -LiteralPath $packagePath)) {
    throw "package not found: $packagePath"
}
if ($Screenshot -eq "") {
    $Screenshot = Join-Path $env:TEMP "vqeaf-host-snapshot.png"
}
$screenshotPath = Resolve-FullPath $Screenshot

$wslPackage = To-WslPath $packagePath
$wslScreenshot = To-WslPath $screenshotPath

$ticksArg = if ($Ticks -gt 0) { "$Ticks" } else { "" }
$serveArg = if ($CatalogServer) { "1" } else { "0" }
$projectRoot = To-WslPath (Split-Path $PSScriptRoot -Parent)

function Quote-Bash([string]$Value) {
    return "'" + $Value.Replace("'", "'\''") + "'"
}

$script = @"
set -u
PKG=$(Quote-Bash $wslPackage)
SHOT=$(Quote-Bash $wslScreenshot)
TOUCHES=$(Quote-Bash $Touches)
TICKS=$(Quote-Bash $ticksArg)
TICK_MS=$(Quote-Bash "$TickMs")
SERVE=$(Quote-Bash $serveArg)
PORT=$(Quote-Bash "$CatalogPort")
PROJECT=$(Quote-Bash $projectRoot)
RUNTIME="`$HOME/.cache/qeaf/qeaf-run-host"
SRC=/mnt/d/os-system/LinuxViolet/tools/qeaf
if [ ! -x "`$RUNTIME" ]; then
    echo "building qeaf-run-host (ABI 2-9 runtime) once ..."
    mkdir -p "`$(dirname "`$RUNTIME")"
    ( cd "`$SRC" && gcc -O2 -w -Iinclude -I../ui-kit -I../vqg/engine -o "`$RUNTIME" \
        src/qeaf-run.c src/qeaf_host.c src/qen_loader.c ../ui-kit/nova-ui.c \
        ../ui-kit/nova-status.c ../ui-kit/nova-clipboard.c ../ui-kit/nova-kb.c -lm ) || exit 1
fi
SERVER=""
if [ "`$SERVE" = "1" ]; then
    ( cd "`$PROJECT" && exec python3 tools/catalog_server.py --port "`$PORT" ) >/tmp/qeaf-catalog-server.log 2>&1 &
    SERVER=`$!
    sleep 1
    echo "catalog server: http://127.0.0.1:`$PORT/catalog.txt (pid `$SERVER)"
fi
SNAP=""
if [ -n "`$SHOT" ]; then SNAP=/tmp/qeaf-host-snapshot.ppm; rm -f "`$SNAP"; fi
QEAF_HEADLESS=1 \
QEAF_TEST_TOUCHES="`$TOUCHES" \
QEAF_TEST_TICKS="`$TICKS" \
QEAF_TICK_MS="`$TICK_MS" \
QEAF_SNAPSHOT="`$SNAP" \
    "`$RUNTIME" "`$PKG"
CODE=`$?
if [ -n "`$SERVER" ]; then kill "`$SERVER" 2>/dev/null; echo "---- catalog server log:"; cat /tmp/qeaf-catalog-server.log; fi
if [ -n "`$SHOT" ] && [ -f "`$SNAP" ]; then
    python3 "`$SRC/ppm2png.py" "`$SNAP" "`$SHOT"
fi
echo "---- qeaf-run-host exit: `$CODE"
if [ -n "`$SHOT" ] && [ -f "`$SHOT" ]; then echo "---- screenshot: `$SHOT"; fi
exit `$CODE
"@

$tempScript = Join-Path $env:TEMP ("qeaf-run-host-" + [guid]::NewGuid().ToString("N") + ".sh")
try {
    # LF line endings: bash on Linux chokes on CRLF.
    [System.IO.File]::WriteAllText($tempScript, $script.Replace("`r`n", "`n"),
                                  [System.Text.UTF8Encoding]::new($false))
    $wslScript = To-WslPath $tempScript
    & wsl -d Ubuntu -- bash "$wslScript"
    exit $LASTEXITCODE
}
finally {
    Remove-Item -LiteralPath $tempScript -ErrorAction SilentlyContinue
}
