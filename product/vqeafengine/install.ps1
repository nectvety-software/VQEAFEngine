param([switch]$DryRun)

$ErrorActionPreference = 'Stop'
$product = Split-Path -Parent $PSScriptRoot
$repo = Split-Path -Parent $product
$msi = Join-Path $repo 'dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi'
$log = Join-Path $repo 'reports\install-vqeafengine-icon.log'
$msiLog = Join-Path $repo 'reports\install-vqeafengine-icon-msi.log'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
$isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

# Discovery must be verifiable without elevation, so the dry run comes before the
# UAC hand-off. Previously -DryRun elevated first and could never report anything.
"MSI=$msi"
"MSI_EXISTS=$(Test-Path -LiteralPath $msi)"
"SHA256=$((Get-FileHash -LiteralPath $msi -Algorithm SHA256).Hash)"
"ADMIN=$isAdmin"

if ($DryRun) { 'DRYRUN_OK'; exit 0 }

if (-not $isAdmin -and $env:VQEAFENGINE_INSTALL_ELEVATED -ne '1') {
    $env:VQEAFENGINE_INSTALL_ELEVATED = '1'
    $elevated = Start-Process -FilePath 'powershell.exe' `
        -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath) `
        -Verb RunAs -Wait -PassThru
    exit $elevated.ExitCode
}

if (-not $isAdmin) { throw 'Run this script from an Administrator PowerShell.' }

"START $(Get-Date -Format o)" | Set-Content -LiteralPath $log
Get-Process -Name VQEAFEngine -ErrorAction SilentlyContinue | Stop-Process -Force
$proc = Start-Process -FilePath msiexec.exe -ArgumentList "/i $msi /qn /norestart /L*v $msiLog" -Wait -PassThru
"INSTALL_EXIT=$($proc.ExitCode)" | Tee-Object -FilePath $log -Append
if ($proc.ExitCode -ne 0) { throw "MSI install failed with exit $($proc.ExitCode)" }

$deadline = (Get-Date).AddMinutes(3)
while ((Get-Date) -lt $deadline) {
    $exe = Test-Path -LiteralPath 'C:\Program Files\VQEAFEngine\VQEAFEngine.exe'
    $reg = @(Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*','HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*' -ErrorAction SilentlyContinue |
        Where-Object { $_.DisplayName -eq 'VQEAFEngine' })
    if ($exe -and $reg.Count -gt 0) {
        "INSTALLED=$($reg[0].DisplayVersion) EXE=$exe" | Tee-Object -FilePath $log -Append
        # Verify the two fixes this build carries, from the installed tree rather
        # than the installer's exit code: a successful msiexec still ships the
        # old payload if the overlay was stale when it was frozen.
        $theme = 'C:\Program Files\VQEAFEngine\app\resources\dark_theme.qss'
        if (Test-Path -LiteralPath $theme) {
            $qss = Get-Content -LiteralPath $theme -Raw
            $left = [bool]($qss -match '#SidebarButton,\s*#SidebarUtility\s*\{[^}]*text-align:left')
            "THEME_LEFT_ALIGN=$left" | Tee-Object -FilePath $log -Append
        } else {
            "THEME_LEFT_ALIGN=NO_QSS_AT_$theme" | Tee-Object -FilePath $log -Append
        }
        $state = 'C:\Program Files\VQEAFEngine\app\window_state.py'
        if (Test-Path -LiteralPath $state) {
            $src = Get-Content -LiteralPath $state -Raw
            "CORNERS_MASKED=$([bool]($src -match 'QBitmap'))" | Tee-Object -FilePath $log -Append
        } else {
            "CORNERS_MASKED=PYC_IN_EXE_ONLY" | Tee-Object -FilePath $log -Append
        }
        'DONE'
        exit 0
    }
    Start-Sleep -Seconds 2
}
throw 'Install did not complete within 3 minutes'
