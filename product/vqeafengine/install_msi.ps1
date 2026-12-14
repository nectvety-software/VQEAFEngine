param([switch]$DryRun)

# Install VQEAFEngine's perMachine MSI. Must run elevated: it writes to
# C:\Program Files and HKLM, and msiexec returns 103 without an admin token.
# The dry run works unelevated so the discovery can be verified first.

$ErrorActionPreference = 'Stop'
$repo = 'D:\desktop-webapps\VQEAFEngine'
$msi = Join-Path $repo 'dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi'
$log = Join-Path $repo 'reports\install-20261205-msi.log'
$result = Join-Path $repo 'reports\install-20261205.log'

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$isAdmin = (New-Object Security.Principal.WindowsPrincipal($identity)).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)

"MSI=$msi"
"MSI_EXISTS=$(Test-Path -LiteralPath $msi)"
"SHA256=$((Get-FileHash -LiteralPath $msi -Algorithm SHA256).Hash)"
"ADMIN=$isAdmin"

if ($DryRun) { 'DRYRUN_OK'; exit 0 }

if (-not $isAdmin) { throw 'This MSI needs an Administrator PowerShell (msiexec exit 103 otherwise).' }

# The app must not hold its files while the MSI replaces them.
Get-Process -Name VQEAFEngine -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 1500

$arguments = @('/i', "`"$msi`"", '/qn', '/norestart', '/L*v', "`"$log`"")
$process = Start-Process -FilePath 'msiexec.exe' -ArgumentList $arguments -PassThru -Wait
"INSTALL_EXIT=$($process.ExitCode)" | Tee-Object -FilePath $result -Append
if ($process.ExitCode -ne 0) { throw "msiexec failed with exit $($process.ExitCode); see $log" }

# Trust the registry and the file, never the exit code alone.
$key = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*'
$entry = Get-ItemProperty $key -ErrorAction SilentlyContinue |
    Where-Object { $_.DisplayName -eq 'VQEAFEngine' } | Select-Object -First 1
if (-not $entry) { throw 'No VQEAFEngine entry in Add/Remove after install.' }
"VERSION=$($entry.DisplayVersion)" | Tee-Object -FilePath $result -Append
"PRODUCTCODE=$($entry.PSChildName)" | Tee-Object -FilePath $result -Append
"LOCATION=$($entry.InstallLocation)" | Tee-Object -FilePath $result -Append

$exe = Join-Path $entry.InstallLocation 'VQEAFEngine.exe'
if (-not (Test-Path -LiteralPath $exe)) {
    $exe = (Get-ChildItem -Path $entry.InstallLocation -Filter 'VQEAFEngine.exe' -Recurse -ErrorAction SilentlyContinue |
        Select-Object -First 1).FullName
}
if ($exe -and (Test-Path -LiteralPath $exe)) {
    $info = Get-Item -LiteralPath $exe
    "EXE=$exe" | Tee-Object -FilePath $result -Append
    "EXE_BYTES=$($info.Length)" | Tee-Object -FilePath $result -Append
    "EXE_VERSION=$($info.VersionInfo.ProductVersion)" | Tee-Object -FilePath $result -Append
} else {
    'EXE=MISSING' | Tee-Object -FilePath $result -Append
}

# The two fixes this build carries, proven from the installed tree.
$installed = Join-Path $entry.InstallLocation 'resources\dark_theme.qss'
if (Test-Path -LiteralPath $installed) {
    $qss = Get-Content -LiteralPath $installed -Raw
    "THEME_LEFT_ALIGN=$($qss -match '#SidebarButton,\s*#SidebarUtility\s*\{\s*text-align:left')" |
        Tee-Object -FilePath $result -Append
} else {
    "THEME_LEFT_ALIGN=NO_QSS_AT_$installed" | Tee-Object -FilePath $result -Append
}

'INSTALL_OK' | Tee-Object -FilePath $result -Append
