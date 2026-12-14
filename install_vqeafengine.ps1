# Install VQEAFEngine (perMachine) with elevation.
#
# The agent session runs with a filtered token that has no
# BUILTIN\Administrators, so it cannot write C:\Program Files or register a
# perMachine product. This script must be started by a human: it self-elevates
# and then hands the MSI to msiexec.
#
# Usage (from Explorer: right-click -> Run with PowerShell, or from a terminal):
#   powershell -NoProfile -ExecutionPolicy Bypass -File install_vqeafengine.ps1
#
# Optional:
#   -Msi <path>   override the package (default: newest in dist-vqeafengine)
#   -Quiet        no msiexec UI; the log is still written
#   -KeepOld      do not remove the previously installed product first
#
# By default every earlier VQEAFEngine install is uninstalled before the new
# package runs. The MSI declares AllowSameVersionUpgrades, so msiexec would do
# this on its own, but making it an explicit, verified step means "the old
# version is gone" is proved rather than assumed.

[CmdletBinding()]
param(
    [string]$Msi,
    [switch]$Quiet,
    [switch]$KeepOld
)

$ErrorActionPreference = 'Stop'

# Same UpgradeCode as product\vqeafengine\VQEAFEngine.wxs. Every build shares it,
# which is what makes old and new packages the same product line.
$UpgradeCode = '07F07CA9-61EE-453C-8CE9-6C5EFB305E34'

function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    (New-Object Security.Principal.WindowsPrincipal($id)).IsInRole(
        [Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Get-InstalledProducts {
    $keys = @(
        'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*',
        'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*'
    )
    $seen = @{}
    foreach ($key in $keys) {
        Get-ItemProperty $key -ErrorAction SilentlyContinue | ForEach-Object {
            if ($_.DisplayName -eq 'VQEAFEngine' -and $_.PSChildName -match '^\{[0-9A-Fa-f-]+\}$') {
                $code = $_.PSChildName.ToUpperInvariant()
                if (-not $seen.ContainsKey($code)) {
                    $seen[$code] = [pscustomobject]@{
                        ProductCode = $code
                        Version     = $_.DisplayVersion
                        Location    = $_.InstallLocation
                    }
                }
            }
        }
    }
    $seen.Values
}

if (-not (Test-Admin)) {
    Write-Host '[VQEAFEngine] Not elevated - relaunching with UAC...' -ForegroundColor Yellow
    $argList = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"")
    if ($Msi) { $argList += @('-Msi', "`"$Msi`"") }
    if ($Quiet) { $argList += '-Quiet' }
    if ($KeepOld) { $argList += '-KeepOld' }
    # -Verb RunAs is what raises the consent prompt; without it the child would
    # inherit the same filtered token and fail exactly like the agent did.
    Start-Process -FilePath 'powershell.exe' -ArgumentList $argList -Verb RunAs
    exit 0
}

# The package lives next to this script; $PSScriptRoot is empty only when the
# body is pasted into a console, where the current directory is the best guess.
$root = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }

if (-not $Msi) {
    $candidates = Get-ChildItem (Join-Path $root 'dist-vqeafengine') -Filter '*.msi' -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -notlike '*-user.msi' } |
        Sort-Object LastWriteTime -Descending
    if (-not $candidates) { throw "No MSI found under $root\dist-vqeafengine" }
    $Msi = $candidates[0].FullName
}

if (-not (Test-Path $Msi)) { throw "MSI not found: $Msi" }

$item = Get-Item $Msi
$hash = (Get-FileHash $Msi -Algorithm SHA256).Hash

# Verify against the build receipt when one exists. A green msiexec exit code
# proves nothing about what is inside the package; this is what catches "the
# MSI on disk is not the build I just made".
$receiptPath = Join-Path $item.DirectoryName 'VQEAFEngine-1.0.0-x64.build.json'
if (Test-Path -LiteralPath $receiptPath) {
    $receipt = Get-Content -LiteralPath $receiptPath -Raw | ConvertFrom-Json
    if ($receipt.msi.sha256 -and ($receipt.msi.sha256.ToUpperInvariant() -ne $hash)) {
        throw ("MSI does not match the build receipt - this is not the package that was just built.`n" +
               "  on disk : $hash`n  receipt : $($receipt.msi.sha256)")
    }
    Write-Host "[VQEAFEngine] package matches build receipt" -ForegroundColor Green
} else {
    Write-Host "[VQEAFEngine] no build receipt; installing the MSI as-is" -ForegroundColor DarkYellow
}

Write-Host ''
Write-Host '  VQEAFEngine installer' -ForegroundColor Cyan
Write-Host "  package : $($item.FullName)"
Write-Host ("  size    : {0:N0} bytes" -f $item.Length)
Write-Host "  modified: $($item.LastWriteTime)"
Write-Host "  sha256  : $hash"
Write-Host ''

$log = Join-Path $item.DirectoryName ("install-{0:yyyyMMdd-HHmmss}.log" -f (Get-Date))

# --- Remove the previously installed version -------------------------------
if (-not $KeepOld) {
    $old = @(Get-InstalledProducts)
    if ($old.Count -gt 0) {
        foreach ($product in $old) {
            Write-Host "[VQEAFEngine] removing old version $($product.Version) ($($product.ProductCode))" -ForegroundColor Yellow
            $uninstallLog = Join-Path $item.DirectoryName ("uninstall-{0}-{1:yyyyMMdd-HHmmss}.log" -f $product.ProductCode.Trim('{','}'), (Get-Date))
            $unArgs = @('/x', $product.ProductCode, '/l*v', $uninstallLog, 'REBOOT=ReallySuppress', '/qn')
            $un = Start-Process -FilePath 'msiexec.exe' -ArgumentList $unArgs -Wait -PassThru
            if ($un.ExitCode -ne 0 -and $un.ExitCode -ne 3010 -and $un.ExitCode -ne 1605) {
                throw "Uninstalling the old product failed (exit $($un.ExitCode)). Log: $uninstallLog"
            }
            Write-Host "[VQEAFEngine] old version removed (exit $($un.ExitCode))" -ForegroundColor Green
        }
        # The MSI is gone, but msiexec leaves whatever the package did not own.
        # Clear it so the new install lands on a clean tree.
        $target = Join-Path $env:ProgramFiles 'VQEAFEngine'
        if (Test-Path -LiteralPath $target) {
            $left = @(Get-ChildItem -LiteralPath $target -Recurse -File -ErrorAction SilentlyContinue).Count
            Write-Host "[VQEAFEngine] removing leftover files under $target ($left file(s))" -ForegroundColor Yellow
            Remove-Item -LiteralPath $target -Recurse -Force
        }
        $still = @(Get-InstalledProducts)
        if ($still.Count -gt 0) {
            throw "Old product still registered after uninstall: $($still.ProductCode -join ', ')"
        }
        Write-Host '[VQEAFEngine] verified: no VQEAFEngine product remains registered' -ForegroundColor Green
        Write-Host ''
    } else {
        Write-Host '[VQEAFEngine] no previous VQEAFEngine install found' -ForegroundColor DarkGray
    }
}

# msiexec parses a bare argument list: do NOT quote the switches, only paths.
$msiArgs = @('/i', $Msi, '/l*v', $log, 'REBOOT=ReallySuppress')
if ($Quiet) { $msiArgs += '/qn' } else { $msiArgs += '/passive' }

Write-Host "[VQEAFEngine] running msiexec $($msiArgs -join ' ')" -ForegroundColor Yellow
$proc = Start-Process -FilePath 'msiexec.exe' -ArgumentList $msiArgs -Wait -PassThru
$code = $proc.ExitCode

$meaning = switch ($code) {
    0     { 'success' }
    3010  { 'success, reboot required' }
    1602  { 'cancelled by user' }
    1603  { 'fatal error during installation' }
    1625  { 'blocked by policy' }
    1925  { 'insufficient privileges' }
    default { 'see log' }
}

Write-Host ''
Write-Host "[VQEAFEngine] exit code : $code ($meaning)"
Write-Host "[VQEAFEngine] log       : $log"

$exe = Join-Path $env:ProgramFiles 'VQEAFEngine\VQEAFEngine.exe'
if (Test-Path $exe) {
    Write-Host "[VQEAFEngine] installed : $exe" -ForegroundColor Green
    Write-Host ("[VQEAFEngine] exe sha256: {0}" -f (Get-FileHash $exe -Algorithm SHA256).Hash)
} else {
    Write-Host '[VQEAFEngine] VQEAFEngine.exe not found under Program Files' -ForegroundColor Red
}

if ($code -ne 0 -and $code -ne 3010) {
    throw "Installation failed with exit code $code. Inspect the log above."
}
