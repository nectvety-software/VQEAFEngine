param([switch]$DryRun)

# Remove the installed Rust VQEAFEngine product.
#
# This mirrors install.ps1's elevation hand-off on purpose: the MSI is a
# perMachine install under C:\Program Files, so msiexec needs an elevated
# token. UAC hand-offs exit silently from the parent, which makes stdout a
# liar -- every result is written to the report log instead, and the caller is
# expected to read that file rather than trust the exit code.

$ErrorActionPreference = 'Stop'
$product = Split-Path -Parent $PSScriptRoot
$repo = Split-Path -Parent $product
$log = Join-Path $repo 'reports\uninstall-vqeafengine.log'
$msiLog = Join-Path $repo 'reports\uninstall-vqeafengine-msi.log'
$productCode = '{435EE01D-CF18-4338-B1C0-90EBA987335F}'
$installDir = 'C:\Program Files\VQEAFEngine'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
$isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

# Discovery has to be checkable without elevation, so the dry run runs first.
$registered = Get-ItemProperty `
    "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\$productCode" `
    -ErrorAction SilentlyContinue
"PRODUCT_CODE=$productCode"
"REGISTERED=$([bool]$registered)"
"INSTALL_DIR_EXISTS=$(Test-Path -LiteralPath $installDir)"
"EXE_EXISTS=$(Test-Path -LiteralPath (Join-Path $installDir 'VQEAFEngine.exe'))"
"ADMIN=$isAdmin"

if ($DryRun) { 'DRYRUN_OK'; exit 0 }

if (-not $isAdmin -and $env:VQEAFENGINE_UNINSTALL_ELEVATED -ne '1') {
    $env:VQEAFENGINE_UNINSTALL_ELEVATED = '1'
    $elevated = Start-Process -FilePath 'powershell.exe' `
        -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath) `
        -Verb RunAs -Wait -PassThru
    # The parent cannot vouch for the child; the log is the record.
    exit 0
}

if (-not $isAdmin) { throw 'Run this script from an Administrator PowerShell.' }

"START $(Get-Date -Format o)" | Set-Content -LiteralPath $log

if (-not (Test-Path -LiteralPath $installDir) -and -not $registered) {
    'ALREADY_ABSENT' | Tee-Object -FilePath $log -Append
    exit 0
}

Get-Process -Name VQEAFEngine, qeaf-sim, qeaf-engine -ErrorAction SilentlyContinue |
    Stop-Process -Force -ErrorAction SilentlyContinue

$proc = Start-Process -FilePath msiexec.exe `
    -ArgumentList "/x $productCode /qn /norestart /L*v `"$msiLog`"" -Wait -PassThru
"UNINSTALL_EXIT=$($proc.ExitCode)" | Tee-Object -FilePath $log -Append

# 0 = success, 1605 = already uninstalled, 3010 = success but reboot wanted.
$okCodes = @(0, 1605, 3010)
if ($okCodes -notcontains $proc.ExitCode) {
    "FAILED exit $($proc.ExitCode) -- see $msiLog" | Tee-Object -FilePath $log -Append
    exit $proc.ExitCode
}

Start-Sleep -Seconds 2
$stillDir = Test-Path -LiteralPath $installDir
$stillReg = [bool](Get-ItemProperty `
    "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\$productCode" `
    -ErrorAction SilentlyContinue)
"DIR_AFTER=$stillDir" | Tee-Object -FilePath $log -Append
"REG_AFTER=$stillReg" | Tee-Object -FilePath $log -Append

# Left-over files are the one thing an MSI will not always clean up: the folder
# survives if anything wrote into it after install. Removing it is safe now
# because the product is no longer registered, so nothing owns those files.
if ($stillDir) {
    try {
        Remove-Item -LiteralPath $installDir -Recurse -Force -ErrorAction Stop
        'DIR_REMOVED_MANUALLY=True' | Tee-Object -FilePath $log -Append
    } catch {
        "DIR_REMOVE_FAILED=$($_.Exception.Message)" | Tee-Object -FilePath $log -Append
    }
}

$finalDir = Test-Path -LiteralPath $installDir
$finalReg = [bool](Get-ItemProperty `
    "HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\$productCode" `
    -ErrorAction SilentlyContinue)
"DONE $(Get-Date -Format o)" | Tee-Object -FilePath $log -Append
"FINAL_DIR_EXISTS=$finalDir" | Tee-Object -FilePath $log -Append
"FINAL_REG_EXISTS=$finalReg" | Tee-Object -FilePath $log -Append

if ($finalDir -or $finalReg) { exit 1 }
exit 0
