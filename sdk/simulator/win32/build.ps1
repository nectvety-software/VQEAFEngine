<#
.SYNOPSIS
Build the Windows QEAF host runtime and simulator (qeaf-run-host.exe, qeaf-sim.exe).

.DESCRIPTION
Compiles the NovaLinux QEAF runtime sources (qeaf_host.c, qen_loader.c), the
Windows compatibility layer, the ui-kit subset (nova_stubs.c + nova_kb.c) and
the simulator front-end (qeaf_sim.c) with the VQEAFEngine Zig toolchain.

Outputs:
  build\qeaf-run-host.exe  headless runner (ABI 2-9, QEAF_TEST_* env contract)
  build\qeaf-sim.exe       IDE/CLI simulator with the qeaf-sim CLI contract
                           (--device/--fb/--panel-fb/--keys/--touches/--ui)
#>
[CmdletBinding()]
param(
    [switch]$DebugBuild,
    [string]$Zig = ""
)

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$root = [System.IO.Path]::GetFullPath((Join-Path $here "..\..\.."))
$out = Join-Path $here "build"

function Find-Zig {
    if ($Zig -ne "") { return $Zig }
    if ($env:ZIG) { return $env:ZIG }
    $cached = Join-Path $env:LOCALAPPDATA "VQEAFEngine\toolchain\zig-0.13.0\zig.exe"
    if (Test-Path $cached) { return $cached }
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "zig not found: pass -Zig, set ZIG, or run 'qeaf toolchain install'"
}

$zigExe = Find-Zig
New-Item -ItemType Directory -Force $out | Out-Null

$flags = @(
    "cc", "-target", "x86_64-windows-gnu",
    "-std=c11", "-mno-red-zone",
    "-I", (Join-Path $here "include"),
    "-I", (Join-Path $root "framework\application_api")
)
if ($DebugBuild) {
    $flags += @("-O0", "-g3", "-Wall", "-Wextra")
} else {
    $flags += @("-O2", "-g", "-Wall", "-Wextra")
}

$common = @(
    (Join-Path $here "src\win_compat.c"),
    (Join-Path $here "src\nova_stubs.c"),
    (Join-Path $here "src\nova_kb.c"),
    (Join-Path $here "src\qen_loader.c"),
    (Join-Path $here "src\qeaf_host.c")
)

$hostExe = Join-Path $out "qeaf-run-host.exe"
& $zigExe @flags "-include" "win_compat.h" -o $hostExe @common `
    (Join-Path $here "src\qeaf-run.c") -lws2_32 -lwinhttp
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Output "built $hostExe"

$simExe = Join-Path $out "qeaf-sim.exe"
& $zigExe @flags "-include" "win_compat.h" -o $simExe @common `
    (Join-Path $here "src\qeaf_sim.c") -lws2_32 -lwinhttp -luser32 -lgdi32
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Output "built $simExe"
